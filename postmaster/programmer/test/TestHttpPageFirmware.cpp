#include "infra/stream/ByteInputStream.hpp"
#include "infra/stream/StdVectorInputStream.hpp"
#include "postmaster/programmer/HttpPageFirmware.hpp"
#include "postmaster/programmer/test/FirmwareReceptorMock.hpp"
#include "services/network/test_doubles/HttpRequestParserStub.hpp"
#include "services/network/test_doubles/HttpServerMock.hpp"
#include "gmock/gmock.h"
#include <limits>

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

    // The receptor holds the reader until the test releases it
    void ReceiveData(infra::ConstByteRange data)
    {
        reader.emplace(data);
        released = false;
        EXPECT_CALL(receptor, DataReceived(testing::_)).WillOnce(testing::Invoke([this](infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader)
            {
                heldReader = std::move(reader);
            }));
        page.DataReceived(access.MakeShared<infra::StreamReaderWithRewinding>(*reader));
    }

    void ConsumeAndRelease()
    {
        while (!heldReader->ExtractContiguousRange(std::numeric_limits<uint32_t>::max()).empty())
        {
        }

        heldReader = nullptr;
    }

    std::array<uint8_t, 4> data{ 1, 2, 3, 4 };
    std::optional<infra::ByteInputStreamReader> reader;
    bool released = true;
    infra::AccessedBySharedPtr access{ [this]()
        {
            released = true;
        } };

    testing::StrictMock<application::FirmwareReceptorMock> receptor;
    testing::StrictMock<services::HttpServerConnectionMock> connection;
    services::HttpRequestParserStub parser{ services::HttpVerb::post, "1234" };
    application::HttpPageFirmware page{ "firmware/target" };

    infra::SharedPtr<infra::StreamReaderWithRewinding> heldReader;
    infra::Function<void()> onStopped;
};

TEST_F(HttpPageFirmwareTest, request_stays_open_until_reception_stopped_and_response_sent)
{
    ReceiveData(data);

    EXPECT_CALL(receptor, ReceptionStopped(testing::_)).WillOnce(testing::SaveArg<0>(&onStopped));
    ConsumeAndRelease();
    EXPECT_FALSE(released);

    EXPECT_CALL(connection, SendResponse(testing::Ref(services::httpResponseNoContent)));
    onStopped();
    EXPECT_TRUE(released);
}

TEST_F(HttpPageFirmwareTest, reader_with_part_of_the_content_is_released_for_more)
{
    ReceiveData(infra::Head(infra::MakeRange(data), 2));
    ConsumeAndRelease();
    EXPECT_TRUE(released);

    ReceiveData(infra::DiscardHead(infra::MakeRange(data), 2));
    EXPECT_CALL(receptor, ReceptionStopped(testing::_)).WillOnce(testing::SaveArg<0>(&onStopped));
    ConsumeAndRelease();
    EXPECT_FALSE(released);

    EXPECT_CALL(connection, SendResponse(testing::Ref(services::httpResponseNoContent)));
    onStopped();
}

TEST_F(HttpPageFirmwareTest, closed_connection_between_readers_stops_reception_without_response)
{
    ReceiveData(infra::Head(infra::MakeRange(data), 2));
    ConsumeAndRelease();

    EXPECT_CALL(receptor, ReceptionStopped(testing::_)).WillOnce(testing::InvokeArgument<0>());
    page.Close();
}

TEST_F(HttpPageFirmwareTest, closed_connection_while_receptor_holds_reader_stops_reception_once_released)
{
    ReceiveData(infra::Head(infra::MakeRange(data), 2));
    page.Close();

    EXPECT_CALL(receptor, ReceptionStopped(testing::_)).WillOnce(testing::InvokeArgument<0>());
    ConsumeAndRelease();
    EXPECT_TRUE(released);
}

TEST_F(HttpPageFirmwareTest, closed_connection_while_reception_stops_sends_no_response)
{
    ReceiveData(data);
    EXPECT_CALL(receptor, ReceptionStopped(testing::_)).WillOnce(testing::SaveArg<0>(&onStopped));
    ConsumeAndRelease();

    page.Close();
    onStopped();
    EXPECT_TRUE(released);
}

TEST_F(HttpPageFirmwareTest, content_that_arrives_while_the_receptor_holds_the_reader_counts_once_consumed)
{
    std::vector<uint8_t> received{ 1, 2 };
    infra::StdVectorInputStreamReader growingReader{ received };
    released = false;
    EXPECT_CALL(receptor, DataReceived(testing::_)).WillOnce(testing::Invoke([this](infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader)
        {
            heldReader = std::move(reader);
        }));
    page.DataReceived(access.MakeShared<infra::StreamReaderWithRewinding>(growingReader));

    received.insert(received.end(), { 3, 4 });

    EXPECT_CALL(receptor, ReceptionStopped(testing::_)).WillOnce(testing::InvokeArgument<0>());
    EXPECT_CALL(connection, SendResponse(testing::Ref(services::httpResponseNoContent)));
    ConsumeAndRelease();
    EXPECT_TRUE(released);
}
