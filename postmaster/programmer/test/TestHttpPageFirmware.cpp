#include "infra/stream/StringOutputStream.hpp"
#include "postmaster/programmer/HttpPageFirmware.hpp"
#include "postmaster/programmer/test/FirmwareReceptorMock.hpp"
#include "services/network/test_doubles/HttpRequestParserStub.hpp"
#include "services/network/test_doubles/HttpServerMock.hpp"
#include "gmock/gmock.h"

class HttpPageFirmwareTest
    : public testing::Test
{
public:
    HttpPageFirmwareTest()
    {
        page.SetReceptor(receptor);

        EXPECT_CALL(receptor, ReceptionStarted());
        page.RequestReceived(parser, connection);
    }

    testing::StrictMock<application::FirmwareReceptorMock> receptor;
    testing::StrictMock<services::HttpServerConnectionMock> connection;
    services::HttpRequestParserStub parser{ services::HttpVerb::post, "" };
    application::HttpPageFirmware page{ "firmware/target" };
};

TEST_F(HttpPageFirmwareTest, successful_reception_responds_with_no_content)
{
    EXPECT_CALL(receptor, ReceptionStopped(testing::_)).WillOnce(testing::InvokeArgument<0>());
    EXPECT_CALL(receptor, Error()).WillOnce(testing::Return(std::nullopt));
    EXPECT_CALL(connection, SendResponse(testing::Ref(services::httpResponseNoContent)));
    page.Close();
}

TEST_F(HttpPageFirmwareTest, failed_reception_responds_with_the_error)
{
    EXPECT_CALL(receptor, ReceptionStopped(testing::_)).WillOnce(testing::InvokeArgument<0>());
    EXPECT_CALL(receptor, Error()).WillOnce(testing::Return(infra::BoundedConstString("NACK received")));
    EXPECT_CALL(connection, SendResponse(testing::_)).WillOnce(testing::Invoke([](const services::HttpResponse& response)
        {
            infra::StringOutputStream::WithStorage<64> body;
            response.WriteBody(body);

            EXPECT_EQ("500 Internal Server Error", response.Status());
            EXPECT_EQ("NACK received", body.Storage());
        }));
    page.Close();
}
