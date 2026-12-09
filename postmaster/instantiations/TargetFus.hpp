#ifndef POSTMASTER_TARGET_FUS_HPP
#define POSTMASTER_TARGET_FUS_HPP

#include "infra/event/EventDispatcher.hpp"
#include "postmaster/frontend/AuthenticatedHttpPage.hpp"
#include "postmaster/instantiations/UartCreator.hpp"
#include "postmaster/programmer/FirmwareReceptorResetTarget.hpp"
#include "postmaster/programmer/FusOperation.hpp"
#include "postmaster/programmer/HttpPageFirmware.hpp"
#include "services/st_util/StBootloaderCommunicatorUart.hpp"
#include "services/util/ConfigurationStore.hpp"

namespace main_
{
    // POST to target/fus/delete, target/fus/upgrade or target/fus/start executes that FUS command on an STM32WB target
    struct TargetFus
    {
        TargetFus(UartCreator& uartProgrammerCreator, UartCreator& uartExternalCreator, const services::ConfigurationStoreAccess<bool>& bootloaderOnExternalUart,
            application::Authentication& authentication, hal::GpioPin& reset, hal::GpioPin& boot0)
            : uartProgrammerCreator(uartProgrammerCreator)
            , uartExternalCreator(uartExternalCreator)
            , bootloaderOnExternalUart(bootloaderOnExternalUart)
            , deleteWirelessStack{ *this, authentication, reset, boot0, "target/fus/delete", application::FusOperation::Command::deleteWirelessStack }
            , upgradeWirelessStack{ *this, authentication, reset, boot0, "target/fus/upgrade", application::FusOperation::Command::upgradeWirelessStack }
            , startWirelessStack{ *this, authentication, reset, boot0, "target/fus/start", application::FusOperation::Command::startWirelessStack }
        {}

        struct Session
            : application::BootloaderConnector
        {
            Session(UartCreator& uartCreator, application::FusOperation::Command command, const infra::Function<void(infra::BoundedConstString reason)>& onError)
                : serial{ uartCreator, BootloaderUartConfig() }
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

            infra::ProxyCreator<UartCreator&> serial;
            std::optional<services::StBootloaderCommunicatorUart> communicator;
            infra::Function<void()> onConnected;
            infra::Function<void(infra::BoundedConstString reason)> onError;
            application::FusOperation operation;
        };

        struct Command
        {
            Command(TargetFus& fus, application::Authentication& authentication, hal::GpioPin& reset, hal::GpioPin& boot0, infra::BoundedConstString path, application::FusOperation::Command command)
                : fus(fus)
                , command(command)
                , page{ authentication, path }
                , receptorResetTarget{ reset, boot0, sessionCreator }
            {
                page.page.SetReceptor(receptorResetTarget);
            }

            TargetFus& fus;
            application::FusOperation::Command command;
            application::AuthenticatedHttpPage::WithPage<application::HttpPageFirmware> page;
            application::FirmwareReceptorResetTarget receptorResetTarget;
            infra::CreatorExternal<application::FirmwareReceptor, void()> sessionCreator{ [this]() -> application::FirmwareReceptor&
                {
                    really_assert(!fus.session);
                    fus.session.emplace(*fus.bootloaderOnExternalUart ? fus.uartExternalCreator : fus.uartProgrammerCreator, command, [this](infra::BoundedConstString reason)
                        {
                            receptorResetTarget.Fail(reason);
                        });
                    return fus.session->operation;
                },
                [this]()
                {
                    fus.session->Stop();
                    infra::EventDispatcher::Instance().Schedule([this]()
                        {
                            fus.session = std::nullopt;
                        });
                } };
        };

        UartCreator& uartProgrammerCreator;
        UartCreator& uartExternalCreator;
        services::ConfigurationStoreAccess<bool> bootloaderOnExternalUart;
        std::optional<Session> session;

        Command deleteWirelessStack;
        Command upgradeWirelessStack;
        Command startWirelessStack;
    };
}

#endif
