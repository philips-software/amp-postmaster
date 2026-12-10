#include "infra/util/Tokenizer.hpp"
#include "postmaster/programmer/HttpPageFus.hpp"
#include "postmaster/programmer/test/FirmwareReceptorMock.hpp"
#include "services/network/test_doubles/HttpRequestParserStub.hpp"
#include "services/network/test_doubles/HttpServerMock.hpp"
#include "gmock/gmock.h"

class HttpPageFusTest
    : public testing::Test
{
public:
    HttpPageFusTest()
    {
        page.SetReceptor(receptor);
    }

    bool Serves(infra::BoundedConstString path) const
    {
        return page.ServesRequest(infra::Tokenizer(path, '/'));
    }

    void Request(infra::BoundedConstString path)
    {
        services::HttpRequestParserStub parser{ services::HttpVerb::post, path, "" };
        EXPECT_CALL(receptor, ReceptionStarted());
        page.RequestReceived(parser, connection);
        testing::Mock::VerifyAndClearExpectations(&receptor);
    }

    testing::StrictMock<application::FirmwareReceptorMock> receptor;
    testing::StrictMock<services::HttpServerConnectionMock> connection;
    application::HttpPageFus page;
};

TEST_F(HttpPageFusTest, serves_the_fus_commands)
{
    EXPECT_TRUE(Serves("target/fus/delete"));
    EXPECT_TRUE(Serves("target/fus/upgrade"));
    EXPECT_TRUE(Serves("target/fus/start"));

    EXPECT_FALSE(Serves("target/fus"));
    EXPECT_FALSE(Serves("target/fus/stop"));
    EXPECT_FALSE(Serves("target/fus/start/now"));
    EXPECT_FALSE(Serves("firmware/target"));
}

TEST_F(HttpPageFusTest, requested_command_is_taken_from_the_path)
{
    Request("target/fus/delete");
    EXPECT_EQ(application::FusOperation::Command::deleteWirelessStack, page.RequestedCommand());

    Request("target/fus/upgrade");
    EXPECT_EQ(application::FusOperation::Command::upgradeWirelessStack, page.RequestedCommand());

    Request("target/fus/start");
    EXPECT_EQ(application::FusOperation::Command::startWirelessStack, page.RequestedCommand());
}
