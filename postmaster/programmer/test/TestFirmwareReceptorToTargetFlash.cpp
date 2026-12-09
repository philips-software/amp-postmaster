#include "hal/interfaces/test_doubles/FlashMock.hpp"
#include "infra/stream/ByteInputStream.hpp"
#include "infra/util/test_helper/MockCallback.hpp"
#include "postmaster/programmer/FirmwareReceptorToTargetFlash.hpp"
#include "gmock/gmock.h"

class FirmwareReceptorToTargetFlashTest
    : public testing::Test
{
public:
    void ReceiveData(infra::ByteInputStreamReader& reader)
    {
        released = false;
        receptor.DataReceived(access.MakeShared<infra::StreamReaderWithRewinding>(reader));
    }

    static std::vector<uint8_t> Block(const std::vector<uint8_t>& data)
    {
        std::vector<uint8_t> block(application::FlashImageWriter::blockSize, 0xff);
        std::copy(data.begin(), data.end(), block.begin());
        return block;
    }

    bool released = false;
    infra::AccessedBySharedPtr access{ [this]()
        {
            released = true;
        } };

    testing::StrictMock<hal::FlashMock> flash{ 4, 512 };
    testing::StrictMock<infra::MockCallback<void(infra::BoundedConstString)>> onError;
    application::FirmwareReceptorToTargetFlash receptor{ [this](infra::BoundedConstString reason)
        {
            onError.callback(reason);
        } };
};

TEST_F(FirmwareReceptorToTargetFlashTest, data_is_held_until_flash_is_available)
{
    receptor.ReceptionStarted();

    std::array<uint8_t, 4> data{ 1, 2, 3, 4 };
    infra::ByteInputStreamReader reader(data);
    ReceiveData(reader);
    EXPECT_FALSE(released);

    receptor.FlashAvailable(flash);
    EXPECT_TRUE(released);

    EXPECT_CALL(flash, eraseSectorsMock(0, 1));
    receptor.ReceptionStopped(infra::MockFunction<void()>());

    EXPECT_CALL(flash, writeBufferMock(Block({ 1, 2, 3, 4 }), 0));
    flash.done();
    flash.done();
}

TEST_F(FirmwareReceptorToTargetFlashTest, data_is_written_from_the_start_of_flash)
{
    receptor.ReceptionStarted();
    receptor.FlashAvailable(flash);

    std::array<uint8_t, 2> first{ 1, 2 };
    infra::ByteInputStreamReader firstReader(first);
    ReceiveData(firstReader);
    EXPECT_TRUE(released);

    std::array<uint8_t, 2> second{ 3, 4 };
    infra::ByteInputStreamReader secondReader(second);
    ReceiveData(secondReader);
    EXPECT_TRUE(released);

    EXPECT_CALL(flash, eraseSectorsMock(0, 1));
    receptor.ReceptionStopped(infra::MockFunction<void()>());

    EXPECT_CALL(flash, writeBufferMock(Block({ 1, 2, 3, 4 }), 0));
    flash.done();
    flash.done();
}

TEST_F(FirmwareReceptorToTargetFlashTest, image_that_does_not_fit_is_an_error)
{
    receptor.ReceptionStarted();
    receptor.FlashAvailable(flash);

    std::array<uint8_t, 2049> data{};
    infra::ByteInputStreamReader reader(data);

    EXPECT_CALL(onError, callback(infra::BoundedConstString("Image does not fit in flash")));
    ReceiveData(reader);
}
