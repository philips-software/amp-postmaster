#include "hal/interfaces/test_doubles/FlashMock.hpp"
#include "infra/stream/ByteInputStream.hpp"
#include "infra/util/test_helper/MockCallback.hpp"
#include "postmaster/programmer/FirmwareReceptorToTargetFlash.hpp"
#include "gmock/gmock.h"
#include <string>

class FirmwareReceptorToTargetFlashTest
    : public testing::Test
{
public:
    void Create(std::optional<uint32_t> binaryStartAddress = std::nullopt)
    {
        receptor.emplace(binaryStartAddress, [this](infra::BoundedConstString reason)
            {
                onError.callback(reason);
            });
        receptor->ReceptionStarted();
    }

    void ReceiveData(infra::ConstByteRange data)
    {
        infra::ByteInputStreamReader reader(data);
        released = false;
        receptor->DataReceived(access.MakeShared<infra::StreamReaderWithRewinding>(reader));
        EXPECT_TRUE(released);
    }

    void ReceiveText(const std::string& text)
    {
        ReceiveData(infra::StdStringAsByteRange(text));
    }

    static std::vector<uint8_t> Block(uint32_t offset, const std::vector<uint8_t>& data)
    {
        std::vector<uint8_t> block(application::FlashImageWriter::blockSize, 0xff);
        std::copy(data.begin(), data.end(), block.begin() + offset);
        return block;
    }

    void ExpectStopWritesBlock(uint32_t sector, const std::vector<uint8_t>& block, uint32_t address)
    {
        EXPECT_CALL(flash, eraseSectorsMock(sector, sector + 1));
        receptor->ReceptionStopped(infra::MockFunction<void()>());

        EXPECT_CALL(flash, writeBufferMock(block, address));
        flash.done();
        flash.done();
    }

    bool released = false;
    infra::AccessedBySharedPtr access{ [this]()
        {
            released = true;
        } };

    testing::StrictMock<hal::FlashMock> flash{ 4, 512 };
    testing::StrictMock<infra::MockCallback<void(infra::BoundedConstString)>> onError;
    std::optional<application::FirmwareReceptorToTargetFlash> receptor;
};

TEST_F(FirmwareReceptorToTargetFlashTest, data_is_held_until_flash_is_available)
{
    Create();

    std::array<uint8_t, 4> data{ 1, 2, 3, 4 };
    infra::ByteInputStreamReader reader(data);
    receptor->DataReceived(access.MakeShared<infra::StreamReaderWithRewinding>(reader));
    EXPECT_FALSE(released);

    receptor->FlashAvailable(flash);
    EXPECT_TRUE(released);

    ExpectStopWritesBlock(0, Block(0, { 1, 2, 3, 4 }), 0);
}

TEST_F(FirmwareReceptorToTargetFlashTest, binary_image_is_written_from_the_start_of_flash)
{
    Create();
    receptor->FlashAvailable(flash);

    ReceiveData(std::array<uint8_t, 2>{ 1, 2 });
    ReceiveData(std::array<uint8_t, 2>{ 3, 4 });

    ExpectStopWritesBlock(0, Block(0, { 1, 2, 3, 4 }), 0);
}

TEST_F(FirmwareReceptorToTargetFlashTest, binary_image_is_written_from_its_start_address)
{
    Create(0x08000404);
    receptor->FlashAvailable(flash);

    ReceiveText(":abc");

    ExpectStopWritesBlock(2, Block(4, { ':', 'a', 'b', 'c' }), 1024);
}

TEST_F(FirmwareReceptorToTargetFlashTest, reader_that_yields_no_data_is_released)
{
    class ReaderClaimingData
        : public infra::StreamReaderWithRewinding
    {
    public:
        void Extract(infra::ByteRange range, infra::StreamErrorPolicy& errorPolicy) override
        {}

        uint8_t Peek(infra::StreamErrorPolicy& errorPolicy) override
        {
            return 0;
        }

        infra::ConstByteRange ExtractContiguousRange(std::size_t max) override
        {
            return {};
        }

        infra::ConstByteRange PeekContiguousRange(std::size_t start) override
        {
            return {};
        }

        bool Empty() const override
        {
            return false;
        }

        std::size_t Available() const override
        {
            return 1;
        }

        std::size_t ConstructSaveMarker() const override
        {
            return 0;
        }

        void Rewind(std::size_t marker) override
        {}
    };

    Create(0x08000000);
    receptor->FlashAvailable(flash);

    ReaderClaimingData reader;
    receptor->DataReceived(access.MakeShared<infra::StreamReaderWithRewinding>(reader));
    EXPECT_TRUE(released);
}

TEST_F(FirmwareReceptorToTargetFlashTest, intel_hex_image_is_written_at_its_addresses)
{
    Create();
    receptor->FlashAvailable(flash);

    ReceiveText(":020000040800F2\r\n:040010000102");
    ReceiveText("0304E2\r\n:00000001FF\r\n");

    ExpectStopWritesBlock(0, Block(16, { 1, 2, 3, 4 }), 0);
}

TEST_F(FirmwareReceptorToTargetFlashTest, incomplete_intel_hex_image_is_an_error)
{
    Create();
    receptor->FlashAvailable(flash);

    ReceiveText(":020000040800F2\r\n:0400100001020304E2\r\n");

    EXPECT_CALL(onError, callback(infra::BoundedConstString("Intel HEX image is incomplete")));
    receptor->ReceptionStopped([] {});
}

TEST_F(FirmwareReceptorToTargetFlashTest, invalid_intel_hex_image_is_an_error)
{
    Create();
    receptor->FlashAvailable(flash);

    EXPECT_CALL(onError, callback(infra::BoundedConstString("Intel HEX checksum error")));
    std::string text(":01000000AA56\r\n");
    infra::ByteInputStreamReader reader(infra::StdStringAsByteRange(text));
    receptor->DataReceived(access.MakeShared<infra::StreamReaderWithRewinding>(reader));
}

TEST_F(FirmwareReceptorToTargetFlashTest, image_below_flash_is_an_error)
{
    Create(0x07fffffc);
    receptor->FlashAvailable(flash);

    EXPECT_CALL(onError, callback(infra::BoundedConstString("Image does not fit in flash")));
    std::array<uint8_t, 4> data{ 1, 2, 3, 4 };
    infra::ByteInputStreamReader reader(data);
    receptor->DataReceived(access.MakeShared<infra::StreamReaderWithRewinding>(reader));
}

TEST_F(FirmwareReceptorToTargetFlashTest, image_beyond_flash_is_an_error)
{
    Create();
    receptor->FlashAvailable(flash);

    EXPECT_CALL(onError, callback(infra::BoundedConstString("Image does not fit in flash")));
    std::array<uint8_t, 2049> data{};
    infra::ByteInputStreamReader reader(data);
    receptor->DataReceived(access.MakeShared<infra::StreamReaderWithRewinding>(reader));
}
