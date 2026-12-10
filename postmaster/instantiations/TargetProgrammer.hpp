#ifndef POSTMASTER_TARGET_PROGRAMMER_HPP
#define POSTMASTER_TARGET_PROGRAMMER_HPP

#include "infra/event/EventDispatcher.hpp"
#include "infra/util/Function.hpp"
#include "postmaster/instantiations/TargetBootloaderSession.hpp"
#include "postmaster/instantiations/UartCreator.hpp"
#include "postmaster/programmer/FirmwareReceptorReporting.hpp"
#include "postmaster/programmer/FirmwareReceptorResetTarget.hpp"
#include "postmaster/programmer/HttpPageFirmware.hpp"
#include "services/util/ConfigurationStore.hpp"

namespace main_
{
    struct TargetProgrammer
    {
        TargetProgrammer(TargetBootloaderSession& session, UartCreator& uartProgrammerCreator, UartCreator& uartExternalCreator, const services::ConfigurationStoreAccess<bool>& bootloaderOnExternalUart,
            application::HttpPageFirmware& page, hal::GpioPin& reset, hal::GpioPin& boot0, const infra::Function<void(bool receiving)>& receiving)
            : session(session)
            , uartProgrammerCreator(uartProgrammerCreator)
            , uartExternalCreator(uartExternalCreator)
            , bootloaderOnExternalUart(bootloaderOnExternalUart)
            , page(page)
            , receptorResetTarget(reset, boot0, stateCreator)
            , firmwareReceptorReporting(receptorResetTarget, receiving)
            , stateCreator([this]() -> application::FirmwareReceptor&
                  {
                      really_assert(std::holds_alternative<std::monostate>(this->session));
                      auto& state = this->session.emplace<ProgrammingSession>(*this->bootloaderOnExternalUart ? this->uartExternalCreator : this->uartProgrammerCreator, this->page.Address(),
                          [this](infra::BoundedConstString reason)
                          {
                              receptorResetTarget.Fail(reason);
                          });
                      return state.receptor;
                  },
                  [this]()
                  {
                      std::get<ProgrammingSession>(this->session).Stop();
                      // The state is not destroyed immediately; any scheduled UART data must first be processed. By scheduling
                      // this as an event, other events are first handled
                      infra::EventDispatcher::Instance().Schedule([this]()
                          {
                              this->session.emplace<std::monostate>();
                          });
                  })
        {
            this->page.SetReceptor(firmwareReceptorReporting);
        }

        ~TargetProgrammer()
        {
            page.ResetReceptor("Destructing");
        }

        TargetBootloaderSession& session;
        UartCreator& uartProgrammerCreator;
        UartCreator& uartExternalCreator;
        services::ConfigurationStoreAccess<bool> bootloaderOnExternalUart;
        application::HttpPageFirmware& page;

        application::FirmwareReceptorResetTarget receptorResetTarget;
        application::FirmwareReceptorReporting firmwareReceptorReporting;
        infra::CreatorExternal<application::FirmwareReceptor, void()> stateCreator;
    };
}

#endif
