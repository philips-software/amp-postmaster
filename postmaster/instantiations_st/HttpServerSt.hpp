#ifndef POSTMASTER_HTTP_SERVER_ST_HPP
#define POSTMASTER_HTTP_SERVER_ST_HPP

#include "hal/interfaces/SerialCommunication.hpp"
#include "hal_st/stm32fxxx/GpioStm.hpp"
#include "hal_st/stm32fxxx/UartStm.hpp"
#include "postmaster/application/TraceForwarder.hpp"
#include "postmaster/instantiations/HttpServer.hpp"
#include "services/network/Connection.hpp"

namespace main_
{
    struct HttpServerSt
        : public HttpServer
    {
        HttpServerSt(services::ConnectionFactory& connectionFactory, services::ConfigurationStoreAccess<infra::BoundedString>& hostname,
            services::ConfigurationStoreAccess<infra::BoundedString>& attributes, services::ConfigurationStoreAccess<infra::BoundedString>& password,
            application::Authentication& authentication, application::PostmasterDiscovery& postmasterDiscovery,
            UartCreator& uartProgrammerCreator, UartCreator& uartExternalCreator, hal::Flash& upgradeFlash, hal::Reset& reset, const infra::Function<void(bool open, services::IPAddress address)>& reporter, const infra::Function<void(bool receiving)>& receivingTarget, const infra::Function<void(bool receiving)>& receivingSelf);

        hal::GpioPinStm resetTarget{ hal::Port::B, 4 };
        hal::GpioPinStm boot0{ hal::Port::B, 5 };
    };

    struct TraceForwarderSt
    {
        TraceForwarderSt(services::ConnectionFactory& connectionFactory)
            : forwarder(connectionFactory, bufferedTraceUart)
        {}

        hal::GpioPinStm traceRx{ hal::Port::C, 7 };
        hal::UartStm traceUart{ 6, hal::dummyPinStm, traceRx };
        hal::BufferedSerialCommunicationOnUnbuffered::WithStorage<1024> bufferedTraceUart{ traceUart };

        application::TraceForwarder forwarder;
    };
}

#endif
