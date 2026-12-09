#include "hal/interfaces/test_doubles/FlashMock.hpp"
#include "infra/util/test_helper/MockCallback.hpp"
#include "postmaster/programmer/FlashImageWriter.hpp"
#include "gmock/gmock.h"
#include <numeric>

class FlashImageWriterTest
    : public testing::Test
{
public:
    static std::vector<uint8_t> Block(uint32_t offset, const std::vector<uint8_t>& data)
    {
        std::vector<uint8_t> block(application::FlashImageWriter::blockSize, 0xff);
        std::copy(data.begin(), data.end(), block.begin() + offset);
        return block;
    }

    testing::StrictMock<hal::FlashMock> flash{ 4, 512 };
    testing::StrictMock<infra::MockCallback<void(infra::BoundedConstString)>> onError;
    application::FlashImageWriter writer{ flash, [this](infra::BoundedConstString reason)
        {
            onError.callback(reason);
        } };
};

TEST_F(FlashImageWriterTest, full_block_is_written_after_erasing_its_sector)
{
    std::vector<uint8_t> data(256);
    std::iota(data.begin(), data.end(), 0);

    EXPECT_CALL(flash, eraseSectorsMock(0, 1));
    writer.Write(0, data, infra::MockFunction<void()>());

    EXPECT_CALL(flash, writeBufferMock(data, 0));
    flash.done();

    flash.done();
}

TEST_F(FlashImageWriterTest, partial_block_is_padded_with_ff_on_flush)
{
    std::vector<uint8_t> data{ 1, 2, 3, 4 };
    writer.Write(0, data, infra::MockFunction<void()>());

    EXPECT_CALL(flash, eraseSectorsMock(0, 1));
    writer.Flush(infra::MockFunction<void()>());

    EXPECT_CALL(flash, writeBufferMock(Block(0, data), 0));
    flash.done();
    flash.done();
}

TEST_F(FlashImageWriterTest, parts_in_one_block_are_combined_with_ff_in_between)
{
    std::vector<uint8_t> first{ 1, 2 };
    std::vector<uint8_t> second{ 3, 4 };
    writer.Write(0, first, infra::MockFunction<void()>());
    writer.Write(8, second, infra::MockFunction<void()>());

    EXPECT_CALL(flash, eraseSectorsMock(0, 1));
    writer.Flush(infra::MockFunction<void()>());

    EXPECT_CALL(flash, writeBufferMock(Block(0, { 1, 2, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 3, 4 }), 0));
    flash.done();
    flash.done();
}

TEST_F(FlashImageWriterTest, sector_is_erased_once)
{
    std::vector<uint8_t> data(512, 5);

    EXPECT_CALL(flash, eraseSectorsMock(0, 1));
    writer.Write(0, data, infra::MockFunction<void()>());

    EXPECT_CALL(flash, writeBufferMock(Block(0, std::vector<uint8_t>(256, 5)), 0));
    flash.done();

    EXPECT_CALL(flash, writeBufferMock(Block(0, std::vector<uint8_t>(256, 5)), 256));
    flash.done();

    flash.done();
}

TEST_F(FlashImageWriterTest, only_sectors_of_the_image_are_erased)
{
    std::vector<uint8_t> data{ 1, 2, 3, 4 };
    writer.Write(1028, data, infra::MockFunction<void()>());

    EXPECT_CALL(flash, eraseSectorsMock(2, 3));
    writer.Flush(infra::MockFunction<void()>());

    EXPECT_CALL(flash, writeBufferMock(Block(4, data), 1024));
    flash.done();
    flash.done();
}

TEST_F(FlashImageWriterTest, part_in_next_block_writes_previous_block)
{
    std::vector<uint8_t> first{ 1 };
    std::vector<uint8_t> second{ 2 };
    writer.Write(0, first, infra::MockFunction<void()>());

    EXPECT_CALL(flash, eraseSectorsMock(0, 1));
    writer.Write(256, second, infra::MockFunction<void()>());

    EXPECT_CALL(flash, writeBufferMock(Block(0, first), 0));
    flash.done();
    flash.done();

    EXPECT_CALL(flash, writeBufferMock(Block(0, second), 256));
    writer.Flush(infra::MockFunction<void()>());
    flash.done();
}

TEST_F(FlashImageWriterTest, decreasing_address_is_an_error)
{
    std::vector<uint8_t> data{ 1 };
    writer.Write(8, data, infra::MockFunction<void()>());

    EXPECT_CALL(onError, callback(infra::BoundedConstString("Image is not in increasing order of address")));
    writer.Write(4, data, [] {});
}

TEST_F(FlashImageWriterTest, image_beyond_flash_is_an_error)
{
    std::vector<uint8_t> data{ 1, 2 };

    EXPECT_CALL(onError, callback(infra::BoundedConstString("Image does not fit in flash")));
    writer.Write(2047, data, [] {});
}
