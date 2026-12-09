#ifndef POSTMASTER_TARGET_PROGRAMMER_HPP
#define POSTMASTER_TARGET_PROGRAMMER_HPP

#include "infra/event/EventDispatcher.hpp"
#include "infra/util/Function.hpp"
#include "postmaster/instantiations/UartCreator.hpp"
#include "postmaster/programmer/FirmwareReceptorReporting.hpp"
#include "postmaster/programmer/FirmwareReceptorResetTarget.hpp"
#include "postmaster/programmer/FirmwareReceptorToTargetFlash.hpp"
#include "postmaster/programmer/HttpPageFirmware.hpp"
#include "postmaster/programmer/TargetFlash.hpp"
#include "services/st_util/StBootloaderCommunicatorUart.hpp"
#include "services/util/ConfigurationStore.hpp"

namespace main_
{
    struct TargetProgrammer
    {
        TargetProgrammer(UartCreator& uartProgrammerCreator, UartCreator& uartExternalCreator, const services::ConfigurationStoreAccess<bool>& bootloaderOnExternalUart,
            application::HttpPageFirmware& page, hal::GpioPin& reset, hal::GpioPin& boot0, const infra::Function<void(bool receiving)>& receiving)
            : uartProgrammerCreator(uartProgrammerCreator)
            , uartExternalCreator(uartExternalCreator)
            , bootloaderOnExternalUart(bootloaderOnExternalUart)
            , page(page)
            , receptorResetTarget(reset, boot0, stateCreator)
            , firmwareReceptorReporting(receptorResetTarget, receiving)
            , stateCreator([this]() -> application::FirmwareReceptor&
                  {
                      really_assert(!state);
                      state.emplace(*this->bootloaderOnExternalUart ? this->uartExternalCreator : this->uartProgrammerCreator, this->page.Address(),
                          [this](infra::BoundedConstString reason)
                          {
                              receptorResetTarget.Fail(reason);
                          });
                      return state->receptor;
                  },
                  [this]()
                  {
                      state->Stop();
                      // The state is not destroyed immediately; any scheduled UART data must first be processed. By scheduling
                      // this as an event, other events are first handled
                      infra::EventDispatcher::Instance().Schedule([this]()
                          {
                              state = std::nullopt;
                          });
                  })
        {
            this->page.SetReceptor(firmwareReceptorReporting);
        }

        ~TargetProgrammer()
        {
            page.ResetReceptor("Destructing");
        }

        struct State
        {
            State(UartCreator& uartCreator, std::optional<uint32_t> binaryStartAddress, const infra::Function<void(infra::BoundedConstString reason)>& onError)
                : onError(onError)
                , serial{ uartCreator, []()
                    {
                        UartConfig config;
                        config.baudrate = 57600;
                        config.parity = UartConfig::Parity::even;
                        return config;
                    }() }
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

        UartCreator& uartProgrammerCreator;
        UartCreator& uartExternalCreator;
        services::ConfigurationStoreAccess<bool> bootloaderOnExternalUart;
        application::HttpPageFirmware& page;

        application::FirmwareReceptorResetTarget receptorResetTarget;
        application::FirmwareReceptorReporting firmwareReceptorReporting;
        std::optional<State> state;
        infra::CreatorExternal<application::FirmwareReceptor, void()> stateCreator;
    };
}

#endif
