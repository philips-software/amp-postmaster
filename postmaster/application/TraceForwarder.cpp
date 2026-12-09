#include "postmaster/application/TraceForwarder.hpp"
#include <limits>

namespace application
{
    TraceForwarder::TraceForwarder(services::ConnectionFactory& connectionFactory, hal::BufferedSerialCommunication& traceUart)
        : hal::BufferedSerialCommunicationObserver(traceUart)
        , listener(connectionFactory.Listen(1023, *this))
    {}

    void TraceForwarder::ConnectionAccepted(infra::AutoResetFunction<void(infra::SharedPtr<services::ConnectionObserver> connectionObserver)>&& createdObserver, services::IPAddress address)
    {
        waitingConnection = std::move(createdObserver);

        if (services::ConnectionObserver::IsAttached())
            services::ConnectionObserver::Close();

        TryAcceptConnection();
    }

    void TraceForwarder::SendStreamAvailable(infra::SharedPtr<infra::StreamWriter>&& writer)
    {
        requestingStream = false;

        infra::StreamErrorPolicy errorPolicy;
        auto& reader = hal::BufferedSerialCommunicationObserver::Subject().Reader();

        while (!reader.Empty() && !writer->Empty())
        {
            auto range = reader.ExtractContiguousRange(writer->Available());
            writer->Insert(range, errorPolicy);
        }

        hal::BufferedSerialCommunicationObserver::Subject().AckReceived();

        DataReceived(); // Trigger a new RequestSendStream if necessary
    }

    void TraceForwarder::DataReceived()
    {
        if (!services::ConnectionObserver::IsAttached())
            DiscardReceivedData();
        else if (!requestingStream && !hal::BufferedSerialCommunicationObserver::Subject().Reader().Empty())
        {
            requestingStream = true;
            services::ConnectionObserver::Subject().RequestSendStream(services::ConnectionObserver::Subject().MaxSendStreamSize());
        }
    }

    void TraceForwarder::TryAcceptConnection()
    {
        requestingStream = false;
        if (waitingConnection != nullptr && !access.Referenced())
            waitingConnection(access.MakeShared(static_cast<services::ConnectionObserver&>(*this)));
    }

    // Without a client nobody empties the buffer, which then overflows
    void TraceForwarder::DiscardReceivedData()
    {
        auto& reader = hal::BufferedSerialCommunicationObserver::Subject().Reader();

        while (!reader.Empty())
            reader.ExtractContiguousRange(std::numeric_limits<std::size_t>::max());

        hal::BufferedSerialCommunicationObserver::Subject().AckReceived();
    }
}
