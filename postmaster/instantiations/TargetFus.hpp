#ifndef POSTMASTER_TARGET_FUS_HPP
#define POSTMASTER_TARGET_FUS_HPP

#include "infra/event/EventDispatcher.hpp"
#include "postmaster/frontend/AuthenticatedHttpPage.hpp"
#include "postmaster/instantiations/TargetBootloaderSession.hpp"
#include "postmaster/instantiations/UartCreator.hpp"
#include "postmaster/programmer/FirmwareReceptorResetTarget.hpp"
#include "postmaster/programmer/HttpPageFus.hpp"
#include "services/util/ConfigurationStore.hpp"

namespace main_
{
    // POST to target/fus/delete, target/fus/upgrade or target/fus/start executes that FUS command on an STM32WB target
    struct TargetFus
    {
        TargetFus(TargetBootloaderSession& session, UartCreator& uartProgrammerCreator, UartCreator& uartExternalCreator, const services::ConfigurationStoreAccess<bool>& bootloaderOnExternalUart,
            application::Authentication& authentication, hal::GpioPin& reset, hal::GpioPin& boot0)
            : session(session)
            , uartProgrammerCreator(uartProgrammerCreator)
            , uartExternalCreator(uartExternalCreator)
            , bootloaderOnExternalUart(bootloaderOnExternalUart)
            , page{ authentication }
            , receptorResetTarget{ reset, boot0, sessionCreator }
        {
            page.page.SetReceptor(receptorResetTarget);
        }

        TargetBootloaderSession& session;
        UartCreator& uartProgrammerCreator;
        UartCreator& uartExternalCreator;
        services::ConfigurationStoreAccess<bool> bootloaderOnExternalUart;

        application::AuthenticatedHttpPage::WithPage<application::HttpPageFus> page;
        application::FirmwareReceptorResetTarget receptorResetTarget;
        infra::CreatorExternal<application::FirmwareReceptor, void()> sessionCreator{ [this]() -> application::FirmwareReceptor&
            {
                really_assert(std::holds_alternative<std::monostate>(session));
                auto& fusSession = session.emplace<FusSession>(*bootloaderOnExternalUart ? uartExternalCreator : uartProgrammerCreator, receptorResetTarget, page.page.RequestedCommand(), [this](infra::BoundedConstString reason)
                    {
                        receptorResetTarget.Fail(reason);
                    });
                return fusSession.operation;
            },
            [this]()
            {
                std::get<FusSession>(session).Stop();
                infra::EventDispatcher::Instance().Schedule([this]()
                    {
                        session.emplace<std::monostate>();
                    });
            } };
    };
}

#endif
