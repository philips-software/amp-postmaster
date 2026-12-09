#include "infra/stream/StringOutputStream.hpp"
#include "postmaster/programmer/HttpPageFirmware.hpp"
#include "postmaster/programmer/test/FirmwareReceptorMock.hpp"
#include "services/network/HttpErrors.hpp"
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
    }

    void StartReception(infra::BoundedConstString query = "")
    {
        parser.query = query;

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
    StartReception();

    EXPECT_CALL(receptor, ReceptionStopped(testing::_)).WillOnce(testing::InvokeArgument<0>());
    EXPECT_CALL(receptor, Error()).WillOnce(testing::Return(std::nullopt));
    EXPECT_CALL(connection, SendResponse(testing::Ref(services::httpResponseNoContent)));
    page.Close();
}

TEST_F(HttpPageFirmwareTest, failed_reception_responds_with_the_error)
{
    StartReception();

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

TEST_F(HttpPageFirmwareTest, request_without_query_has_no_address)
{
    StartReception();

    EXPECT_EQ(std::nullopt, page.Address());
}

TEST_F(HttpPageFirmwareTest, address_is_taken_from_the_query)
{
    StartReception("address=0x080CE000");
    EXPECT_EQ(0x080ce000, page.Address());
}

TEST_F(HttpPageFirmwareTest, address_may_be_decimal)
{
    StartReception("address=134250496");
    EXPECT_EQ(0x08008000, page.Address());
}

TEST_F(HttpPageFirmwareTest, password_in_the_query_is_accepted)
{
    StartReception("p=secret&address=0x08008000");
    EXPECT_EQ(0x08008000, page.Address());
}

TEST_F(HttpPageFirmwareTest, invalid_query_is_a_bad_request)
{
    for (auto query : { "adress=0x08008000", "address=", "address", "address=0x", "address=0x1g", "address=0x100000000", "address=1&x=2" })
    {
        parser.query = infra::BoundedConstString(query);

        EXPECT_CALL(connection, SendResponse(testing::Ref(services::HttpResponseBadRequest::Instance())));
        page.RequestReceived(parser, connection);
    }
}
