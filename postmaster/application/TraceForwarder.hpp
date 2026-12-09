#ifndef POSTMASTER_TRACE_FORWARDER_HPP
#define POSTMASTER_TRACE_FORWARDER_HPP

#include "hal/interfaces/SerialCommunication.hpp"
#include "infra/util/SharedPtr.hpp"
#include "services/network/Connection.hpp"

namespace application
{
    class TraceForwarder
        : private services::ServerConnectionObserverFactory
        , private services::ConnectionObserver
        , private hal::BufferedSerialCommunicationObserver
    {
    public:
        TraceForwarder(services::ConnectionFactory& connectionFactory, hal::BufferedSerialCommunication& traceUart);

    private:
        // Implementation of ServerConnectionObserverFactory
        void ConnectionAccepted(infra::AutoResetFunction<void(infra::SharedPtr<services::ConnectionObserver> connectionObserver)>&& createdObserver, services::IPAddress address) override;

        // Implementation of ConnectionObserver
        void SendStreamAvailable(infra::SharedPtr<infra::StreamWriter>&& writer) override;

        // Implementation of both ConnectionObserver and BufferedSerialCommunicationObserver; only the latter data is processed
        void DataReceived() override;

    private:
        void TryAcceptConnection();
        void DiscardReceivedData();

    private:
        infra::SharedPtr<void> listener;

        infra::AccessedBySharedPtr access{ [this]()
            {
                TryAcceptConnection();
            } };
        infra::AutoResetFunction<void(infra::SharedPtr<services::ConnectionObserver> connectionObserver)> waitingConnection;

        bool requestingStream = false;
    };
}

#endif
