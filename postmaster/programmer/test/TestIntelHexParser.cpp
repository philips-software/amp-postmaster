#include "infra/util/test_helper/MemoryRangeMatcher.hpp"
#include "postmaster/programmer/IntelHexParser.hpp"
#include "gmock/gmock.h"
#include <string>
#include <vector>

class IntelHexParserTest
    : public testing::Test
{
public:
    struct Record
    {
        uint32_t address;
        std::vector<uint8_t> data;

        bool operator==(const Record& other) const = default;
    };

    std::vector<Record> Parse(const std::string& image)
    {
        std::vector<Record> records;

        for (auto c : image)
            if (parser.Feed(c))
                records.push_back({ parser.Address(), std::vector<uint8_t>(parser.Data().begin(), parser.Data().end()) });

        return records;
    }

    application::IntelHexParser parser;
};

TEST_F(IntelHexParserTest, data_record_with_extended_linear_address)
{
    auto records = Parse(":020000040800F2\r\n:0400100001020304E2\r\n:00000001FF\r\n");

    EXPECT_EQ((std::vector<Record>{ { 0x08000010, { 1, 2, 3, 4 } } }), records);
    EXPECT_TRUE(parser.EndOfFile());
    EXPECT_EQ(std::nullopt, parser.Error());
}

TEST_F(IntelHexParserTest, extended_segment_address)
{
    auto records = Parse(":020000021000EC\n:01000000AA55\n");

    EXPECT_EQ((std::vector<Record>{ { 0x00010000, { 0xaa } } }), records);
}

TEST_F(IntelHexParserTest, start_address_records_are_ignored)
{
    auto records = Parse(":0400000508000AE104\n:00000001FF\n");

    EXPECT_TRUE(records.empty());
    EXPECT_EQ(std::nullopt, parser.Error());
}

TEST_F(IntelHexParserTest, lower_case_digits_are_accepted)
{
    auto records = Parse(":01000000aa55\n");

    EXPECT_EQ((std::vector<Record>{ { 0, { 0xaa } } }), records);
}

TEST_F(IntelHexParserTest, wrong_checksum_is_an_error)
{
    Parse(":01000000AA56\n");

    EXPECT_EQ("Intel HEX checksum error", parser.Error());
}

TEST_F(IntelHexParserTest, invalid_character_is_an_error)
{
    Parse(":0100000GAA55\n");

    EXPECT_EQ("Invalid Intel HEX image", parser.Error());
}

TEST_F(IntelHexParserTest, data_after_end_of_file_is_an_error)
{
    Parse(":00000001FF\n:01000000AA55\n");

    EXPECT_EQ("Invalid Intel HEX image", parser.Error());
}

TEST_F(IntelHexParserTest, unsupported_record_type_is_an_error)
{
    Parse(":00000006FA\n");

    EXPECT_EQ("Unsupported Intel HEX record", parser.Error());
}
