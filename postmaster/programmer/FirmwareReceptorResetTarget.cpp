#include "postmaster/programmer/FirmwareReceptorResetTarget.hpp"
#include <limits>

namespace application
{
    FirmwareReceptorResetTarget::FirmwareReceptorResetTarget(hal::GpioPin& reset, hal::GpioPin& boot0, infra::CreatorBase<FirmwareReceptor, void()>& delegateCreator)
        : reset(reset)
        , boot0(boot0)
        , delegateCreator(delegateCreator)
    {}

    void FirmwareReceptorResetTarget::Fail(infra::BoundedConstString reason)
    {
        if (error || !delegate)
            return;

        error.emplace();
        error->assign(reason.substr(0, error->max_size()));
        delegate = std::nullopt;

        if (stopping)
            ResetTargetToApplication();
    }

    void FirmwareReceptorResetTarget::RestartTarget(const infra::Function<void()>& onRestarted)
    {
        this->onRestarted = onRestarted;
        activateReset.emplace(reset, false);

        timer.Start(std::chrono::milliseconds(10), [this]()
            {
                activateReset = std::nullopt;

                timer.Start(std::chrono::milliseconds(100), [this]()
                    {
                        this->onRestarted();
                    });
            });
    }

    void FirmwareReceptorResetTarget::ReceptionStarted()
    {
        starting = true;
        stopping = false;
        error = std::nullopt;
        activateReset.emplace(reset, false);
        activateBoot0.emplace(boot0, true);

        timer.Start(std::chrono::milliseconds(1), [this]()
            {
                activateReset->Set(true);

                timer.Start(std::chrono::milliseconds(1), [this]()
                    {
                        activateReset = std::nullopt;

                        timer.Start(std::chrono::milliseconds(100), [this]()
                            {
                                starting = false;

                                delegate.emplace(delegateCreator);
                                (*delegate)->ReceptionStarted();

                                // The reception stops only after the reader is released, which may happen during DataReceived
                                if (saveReader != nullptr)
                                {
                                    auto reader = std::move(saveReader);
                                    DataReceived(std::move(reader));
                                }
                                else if (stopping)
                                    StopDelegate();
                            });
                    });
            });
    }

    void FirmwareReceptorResetTarget::DataReceived(infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader)
    {
        if (error)
        {
            // A reader may claim to have data, yet not yield it; the next reader then contains that data
            while (!reader->ExtractContiguousRange(std::numeric_limits<uint32_t>::max()).empty())
            {
            }
        }
        else if (starting)
            saveReader = std::move(reader);
        else
            (*delegate)->DataReceived(std::move(reader));
    }

    void FirmwareReceptorResetTarget::ReceptionStopped(const infra::Function<void()>& onDone)
    {
        this->onDone = onDone;
        stopping = true;

        // Without data, the reception may stop before the bootloader started; the delegate is then stopped once created
        if (!starting)
            StopDelegate();
    }

    std::optional<infra::BoundedConstString> FirmwareReceptorResetTarget::Error() const
    {
        if (error)
            return infra::BoundedConstString(*error);
        else
            return std::nullopt;
    }

    void FirmwareReceptorResetTarget::StopDelegate()
    {
        if (delegate)
            (*delegate)->ReceptionStopped([this]()
                {
                    ResetTargetToApplication();
                });
        else
            ResetTargetToApplication();
    }

    void FirmwareReceptorResetTarget::ResetTargetToApplication()
    {
        starting = false;
        delegate = std::nullopt;
        activateBoot0 = std::nullopt;
        activateReset.emplace(reset, false);

        // The pulse must be long enough to discharge the capacitor on the target's reset line
        timer.Start(std::chrono::milliseconds(10), [this]()
            {
                activateReset = std::nullopt;
                stopping = false;
                onDone();
            });
    }
}
