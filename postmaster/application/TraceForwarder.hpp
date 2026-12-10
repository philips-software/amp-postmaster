#ifndef POSTMASTER_TRACE_FORWARDER_HPP
#define POSTMASTER_TRACE_FORWARDER_HPP

#include "hal/interfaces/SerialCommunication.hpp"
#include "infra/event/AtomicTriggerScheduler.hpp"
#include "infra/stream/AtomicByteQueue.hpp"
#include "infra/util/SharedPtr.hpp"
#include "infra/util/WithStorage.hpp"
#include "services/network/Connection.hpp"

namespace application
{
    // Forwards the trace of the target to the client on port 1023. Trace is discarded while there is no client, and dropped
    // when it does not fit in the buffer because the client does not keep up
    class TraceForwarder
        : private services::ServerConnectionObserverFactory
        , private services::ConnectionObserver
    {
    public:
        template<std::size_t Size>
        using WithStorage = infra::WithStorage<TraceForwarder, infra::AtomicByteQueue::WithStorage<Size>>;

        TraceForwarder(infra::AtomicByteQueue& buffer, services::ConnectionFactory& connectionFactory, hal::SerialCommunication& traceUart);
        ~TraceForwarder();

    private:
        // Implementation of ServerConnectionObserverFactory
        void ConnectionAccepted(infra::AutoResetFunction<void(infra::SharedPtr<services::ConnectionObserver> connectionObserver)>&& createdObserver, services::IPAddress address) override;

        // Implementation of ConnectionObserver; data from the client is ignored
        void SendStreamAvailable(infra::SharedPtr<infra::StreamWriter>&& writer) override;
        void DataReceived() override;

    private:
        void TraceReceived();
        void TryAcceptConnection();
        void DiscardReceivedData();

    private:
        infra::AtomicByteQueue& buffer;
        infra::AtomicByteQueueReader reader{ buffer };
        infra::AtomicTriggerScheduler scheduler;
        hal::SerialCommunication& traceUart;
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
