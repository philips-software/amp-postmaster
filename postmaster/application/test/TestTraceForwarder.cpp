#include "hal/interfaces/test_doubles/SerialCommunicationMock.hpp"
#include "infra/event/test_helper/EventDispatcherWithWeakPtrFixture.hpp"
#include "infra/util/Function.hpp"
#include "infra/util/test_helper/MockHelpers.hpp"
#include "postmaster/application/TraceForwarder.hpp"
#include "services/network/test_doubles/ConnectionMock.hpp"
#include "services/network/test_doubles/ConnectionStub.hpp"
#include "gmock/gmock.h"

class TraceForwarderTest
    : public testing::Test
    , public infra::EventDispatcherWithWeakPtrFixture
{
public:
    ~TraceForwarderTest() override
    {
        if (connected)
        {
            EXPECT_CALL(*connection, AbortAndDestroyMock);
            connection->AbortAndDestroy();
        }
    }

    void Connect()
    {
        connectionFactory.NewConnection(*serverConnectionObserverFactory, *connection, services::IPv4AddressLocalHost());
        connected = true;
    }

    void ReceiveTrace(const std::vector<uint8_t>& data)
    {
        serial.dataReceived(data);
        ExecuteAllActions();
    }

    infra::SharedOptional<testing::StrictMock<services::ConnectionStub>> connection;
    infra::SharedPtr<services::Connection> connectionPtr{ connection.Emplace() };
    bool connected = false;

    testing::StrictMock<services::ConnectionFactoryMock> connectionFactory;
    hal::SerialCommunicationMock serial;
    hal::BufferedSerialCommunicationOnUnbuffered::WithStorage<8> bufferedSerial{ serial };
    services::ServerConnectionObserverFactory* serverConnectionObserverFactory = nullptr;
    infra::Execute execute{ [this]
        {
            EXPECT_CALL(connectionFactory, Listen(1023, testing::_, services::IPVersions::both)).WillOnce(testing::DoAll(infra::SaveRef<1>(&serverConnectionObserverFactory), testing::Return(nullptr)));
        } };
    application::TraceForwarder forwarder{ connectionFactory, bufferedSerial };
};

TEST_F(TraceForwarderTest, forwards_trace_to_client)
{
    Connect();

    ReceiveTrace({ 'A', 'B', 'C' });

    EXPECT_EQ("ABC", connection->SentDataAsString());
}

TEST_F(TraceForwarderTest, discards_trace_without_client_instead_of_overflowing)
{
    ReceiveTrace({ 1, 2, 3, 4, 5, 6 });
    ReceiveTrace({ 1, 2, 3, 4, 5, 6 });

    Connect();
    ReceiveTrace({ 'A', 'B' });

    EXPECT_EQ("AB", connection->SentDataAsString());
}
