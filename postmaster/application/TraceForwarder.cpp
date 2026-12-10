#include "postmaster/application/TraceForwarder.hpp"

namespace application
{
    TraceForwarder::TraceForwarder(infra::AtomicByteQueue& buffer, services::ConnectionFactory& connectionFactory, hal::SerialCommunication& traceUart)
        : buffer(buffer)
        , traceUart(traceUart)
        , listener(connectionFactory.Listen(1023, *this))
    {
        // Invoked from the UART interrupt
        traceUart.ReceiveData([this](infra::ConstByteRange data)
            {
                this->buffer.Push(infra::Head(data, this->buffer.MaxSize() - this->buffer.Size()));
                scheduler.Schedule([this]()
                    {
                        TraceReceived();
                    });
            });
    }

    TraceForwarder::~TraceForwarder()
    {
        traceUart.ReceiveData(nullptr);
    }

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

        while (!reader.Empty() && !writer->Empty())
        {
            auto range = reader.ExtractContiguousRange(writer->Available());
            writer->Insert(range, errorPolicy);
        }

        buffer.Pop(reader.ConstructSaveMarker());
        reader.Rewind(0);

        TraceReceived(); // Trigger a new RequestSendStream if necessary
    }

    void TraceForwarder::DataReceived()
    {}

    void TraceForwarder::TraceReceived()
    {
        if (!services::ConnectionObserver::IsAttached())
            DiscardReceivedData();
        else if (!requestingStream && !reader.Empty())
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

    // A client that connects later receives only new trace
    void TraceForwarder::DiscardReceivedData()
    {
        buffer.Pop(buffer.Size());
        reader.Rewind(0);
    }
}
