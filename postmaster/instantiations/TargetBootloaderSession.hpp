#ifndef POSTMASTER_TARGET_BOOTLOADER_SESSION_HPP
#define POSTMASTER_TARGET_BOOTLOADER_SESSION_HPP

#include "infra/event/EventDispatcher.hpp"
#include "infra/util/Function.hpp"
#include "infra/util/ProxyCreator.hpp"
#include "postmaster/instantiations/UartCreator.hpp"
#include "postmaster/programmer/BootloaderConnector.hpp"
#include "postmaster/programmer/FirmwareReceptorResetTarget.hpp"
#include "postmaster/programmer/FirmwareReceptorToTargetFlash.hpp"
#include "postmaster/programmer/FusOperation.hpp"
#include "postmaster/programmer/TargetFlash.hpp"
#include "services/st_util/StBootloaderCommunicatorUart.hpp"
#include <optional>
#include <variant>

namespace main_
{
    // Programs the flash of the target through its bootloader
    struct ProgrammingSession
    {
        ProgrammingSession(UartCreator& uartCreator, std::optional<uint32_t> binaryStartAddress, const infra::Function<void(infra::BoundedConstString reason)>& onError)
            : onError(onError)
            , serial{ uartCreator, BootloaderUartConfig() }
            , communicator(*serial, [this]()
                  {
                      Identify();
                  },
                  onError)
            , receptor(binaryStartAddress, onError)
        {}

        void Stop()
        {
            communicator.Stop();
        }

        void Identify()
        {
            communicator.GetId([this](uint16_t productId)
                {
                    auto flash = targetFlash.Create(productId, communicator);
                    if (flash != nullptr)
                        receptor.FlashAvailable(*flash);
                    else
                        onError("Target not supported");
                });
        }

        infra::Function<void(infra::BoundedConstString reason)> onError;
        infra::ProxyCreator<UartCreator&> serial;
        services::StBootloaderCommunicatorUart communicator;
        application::TargetFlash targetFlash;
        application::FirmwareReceptorToTargetFlash receptor;
    };

    // Executes a FUS command through the bootloader of the target, with which it synchronizes again after each restart
    struct FusSession
        : application::BootloaderConnector
    {
        FusSession(UartCreator& uartCreator, application::FirmwareReceptorResetTarget& resetTarget, application::FusOperation::Command command, const infra::Function<void(infra::BoundedConstString reason)>& onError)
            : resetTarget(resetTarget)
            , serial{ uartCreator, BootloaderUartConfig() }
            , operation(command, *this, onError)
        {}

        void Stop()
        {
            if (communicator)
                communicator->Stop();
        }

        // Implementation of BootloaderConnector
        void Connect(const infra::Function<void()>& onConnected, const infra::Function<void(infra::BoundedConstString reason)>& onError) override
        {
            this->onConnected = onConnected;
            this->onError = onError;
            Stop();

            // The communicator may be executing its own callback, so it is replaced in a separate event
            infra::EventDispatcher::Instance().Schedule([this]()
                {
                    communicator.reset();
                    communicator.emplace(
                        *serial, [this]()
                        {
                            auto connected = this->onConnected;
                            connected();
                        },
                        [this](infra::BoundedConstString reason)
                        {
                            auto failed = this->onError;
                            failed(reason);
                        });
                });
        }

        services::StBootloaderCommunicator& Communicator() override
        {
            return *communicator;
        }

        void RestartTarget(const infra::Function<void()>& onRestarted) override
        {
            Stop();
            resetTarget.RestartTarget(onRestarted);
        }

        application::FirmwareReceptorResetTarget& resetTarget;
        infra::ProxyCreator<UartCreator&> serial;
        std::optional<services::StBootloaderCommunicatorUart> communicator;
        infra::Function<void()> onConnected;
        infra::Function<void(infra::BoundedConstString reason)> onError;
        application::FusOperation operation;
    };

    // Requests use the bootloader of the target one at a time, so they share the storage of their session
    using TargetBootloaderSession = std::variant<std::monostate, ProgrammingSession, FusSession>;
}

#endif
