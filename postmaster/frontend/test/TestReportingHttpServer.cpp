#include "infra/stream/StringInputStream.hpp"
#include "infra/timer/test_helper/ClockFixture.hpp"
#include "infra/util/test_helper/MockHelpers.hpp"
#include "postmaster/frontend/ReportingHttpServer.hpp"
#include "services/network/test_doubles/ConnectionMock.hpp"
#include "services/network/test_doubles/ConnectionStub.hpp"
#include "services/network/test_doubles/HttpServerMock.hpp"
#include "gmock/gmock.h"

class ReportingHttpServerTest
    : public testing::Test
    , public infra::ClockFixture
{
public:
    ReportingHttpServerTest()
        : execute([this]()
              {
                  EXPECT_CALL(connectionFactory, Listen(80, testing::_, services::IPVersions::both)).WillOnce(testing::DoAll(infra::SaveRef<1>(&observerFactory), testing::Return(nullptr)));
              })
        , server(connectionFactory, 80, [](bool open, services::IPAddress address) {})
    {
        server.AddPage(page);
    }

    ~ReportingHttpServerTest() override
    {
        server.Stop(infra::emptyFunction);
    }

    void ExpectRequestForPath(infra::BoundedConstString path, infra::SharedPtr<infra::StreamReaderWithRewinding>& reader)
    {
        EXPECT_CALL(page, ServesRequest(testing::_)).WillOnce(testing::Invoke([path](const infra::Tokenizer& pathTokens)
            {
                EXPECT_EQ(path, pathTokens.TokenAndRest(0));
                return true;
            }));
        EXPECT_CALL(page, RequestReceived(testing::_, testing::_));
        EXPECT_CALL(page, DataReceived(testing::_)).WillOnce(testing::SaveArg<0>(&reader));
    }

    testing::StrictMock<services::ConnectionFactoryMock> connectionFactory;
    services::ServerConnectionObserverFactory* observerFactory = nullptr;
    infra::Execute execute;
    application::ReportingHttpServer::WithBuffer<256> server;
    testing::StrictMock<services::HttpPageMock> page;
};

TEST_F(ReportingHttpServerTest, request_of_connection_that_closed_during_the_request_is_not_handled_again)
{
    testing::StrictMock<services::ConnectionStubWithAckReceivedMock> first;
    infra::SharedPtr<services::ConnectionStub> firstPtr(infra::UnOwnedSharedPtr(first));
    connectionFactory.NewConnection(*observerFactory, first, services::IPv4AddressLocalHost());

    infra::SharedPtr<infra::StreamReaderWithRewinding> firstReader;
    ExpectRequestForPath("first", firstReader);
    first.SimulateDataReceived(infra::MakeStringByteRange("POST /first HTTP/1.1\r\nContent-Length: 0\r\n\r\n"));
    EXPECT_CALL(first, AckReceivedMock());
    ExecuteAllActions();

    EXPECT_CALL(first, AbortAndDestroyMock());
    EXPECT_CALL(page, Close());
    first.AbortAndDestroy();
    firstReader = nullptr;

    testing::StrictMock<services::ConnectionStubWithAckReceivedMock> second;
    infra::SharedPtr<services::ConnectionStub> secondPtr(infra::UnOwnedSharedPtr(second));
    connectionFactory.NewConnection(*observerFactory, second, services::IPv4AddressLocalHost());

    infra::SharedPtr<infra::StreamReaderWithRewinding> secondReader;
    ExpectRequestForPath("second", secondReader);
    second.SimulateDataReceived(infra::MakeStringByteRange("POST /second HTTP/1.1\r\nContent-Length: 0\r\n\r\n"));
    EXPECT_CALL(second, AckReceivedMock());
    ExecuteAllActions();

    EXPECT_CALL(second, AbortAndDestroyMock());
    EXPECT_CALL(page, Close());
    second.AbortAndDestroy();
}
