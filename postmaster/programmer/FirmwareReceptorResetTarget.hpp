#ifndef POSTMASTER_PROGRAMMER_FIRMWARE_RECEPTOR_RESET_TARGET_HPP
#define POSTMASTER_PROGRAMMER_FIRMWARE_RECEPTOR_RESET_TARGET_HPP

#include "hal/interfaces/Gpio.hpp"
#include "infra/timer/Timer.hpp"
#include "infra/util/AutoResetFunction.hpp"
#include "infra/util/ProxyCreator.hpp"
#include "postmaster/programmer/FirmwareReceptor.hpp"

namespace application
{
    class FirmwareReceptorResetTarget
        : public FirmwareReceptor
    {
    public:
        FirmwareReceptorResetTarget(hal::GpioPin& reset, hal::GpioPin& boot0, infra::CreatorBase<FirmwareReceptor, void()>& delegateCreator);

        // Stops programming; the remaining data is discarded and the reception results in an error
        void Fail(infra::BoundedConstString reason);

        // While the delegate programs the target, resets the target, which then starts its bootloader again
        void RestartTarget(const infra::Function<void()>& onRestarted);

        void ReceptionStarted() override;
        void DataReceived(infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader) override;
        void ReceptionStopped(const infra::Function<void()>& onDone) override;
        std::optional<infra::BoundedConstString> Error() const override;

    private:
        void StopDelegate();
        void ResetTargetToApplication();

    private:
        hal::GpioPin& reset;
        hal::GpioPin& boot0;

        infra::CreatorBase<FirmwareReceptor, void()>& delegateCreator;
        std::optional<infra::ProxyCreator<decltype(delegateCreator)>> delegate;

        std::optional<hal::OutputPin> activateBoot0;
        std::optional<hal::OutputPin> activateReset;

        bool starting = false;
        bool stopping = false;
        // A copy, since the reason may be stored in the delegate, which is destroyed before the reception results in the error
        std::optional<infra::BoundedString::WithStorage<48>> error;

        infra::TimerSingleShot timer;
        infra::SharedPtr<infra::StreamReaderWithRewinding> saveReader;

        infra::AutoResetFunction<void()> onDone;
        infra::AutoResetFunction<void()> onRestarted;
    };
}

#endif
