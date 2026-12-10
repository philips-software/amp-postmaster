#include "hal/interfaces/test_doubles/GpioMock.hpp"
#include "infra/stream/ByteInputStream.hpp"
#include "infra/timer/test_helper/ClockFixture.hpp"
#include "infra/util/test_helper/MockCallback.hpp"
#include "infra/util/test_helper/ProxyCreatorMock.hpp"
#include "postmaster/programmer/FirmwareReceptorResetTarget.hpp"
#include "postmaster/programmer/test/FirmwareReceptorMock.hpp"
#include "postmaster/programmer/test/StreamReaderClaimingData.hpp"
#include "gmock/gmock.h"
#include <string>

class FirmwareReceptorResetTargetTest
    : public testing::Test
    , public infra::ClockFixture
{
public:
    void ResetIntoBootloader()
    {
        EXPECT_CALL(reset, Config(hal::PinConfigType::output, false));
        EXPECT_CALL(boot0, Config(hal::PinConfigType::output, true));
        receptor.ReceptionStarted();

        EXPECT_CALL(reset, Set(true));
        ForwardTime(std::chrono::milliseconds(1));

        EXPECT_CALL(reset, ResetConfig());
        ForwardTime(std::chrono::milliseconds(1));
    }

    void StartBootloader()
    {
        ResetIntoBootloader();

        EXPECT_CALL(delegateCreator, Constructed());
        EXPECT_CALL(delegate, ReceptionStarted());
        ForwardTime(std::chrono::milliseconds(100));
    }

    void ExpectResetToApplication()
    {
        EXPECT_CALL(delegateCreator, Destructed());
        EXPECT_CALL(boot0, ResetConfig());
        EXPECT_CALL(reset, Config(hal::PinConfigType::output, false));
    }

    void ReleaseReset()
    {
        EXPECT_CALL(reset, ResetConfig());
        EXPECT_CALL(onDone, callback());
        ForwardTime(std::chrono::milliseconds(10));
    }

    testing::StrictMock<hal::GpioPinMock> reset;
    testing::StrictMock<hal::GpioPinMock> boot0;
    testing::StrictMock<application::FirmwareReceptorMock> delegate;
    testing::StrictMock<infra::CreatorMock<application::FirmwareReceptor, void()>> delegateCreator{ delegate };
    application::FirmwareReceptorResetTarget receptor{ reset, boot0, delegateCreator };
    testing::StrictMock<infra::MockCallback<void()>> onDone;
};

TEST_F(FirmwareReceptorResetTargetTest, programs_target_in_bootloader_and_resets_target_afterwards)
{
    StartBootloader();

    infra::Function<void()> delegateDone;
    EXPECT_CALL(delegate, ReceptionStopped(testing::_)).WillOnce(testing::SaveArg<0>(&delegateDone));
    receptor.ReceptionStopped([this]()
        {
            onDone.callback();
        });

    ExpectResetToApplication();
    delegateDone();

    ReleaseReset();
    EXPECT_EQ(std::nullopt, receptor.Error());
}

TEST_F(FirmwareReceptorResetTargetTest, restart_resets_target_into_its_bootloader_again)
{
    StartBootloader();

    testing::StrictMock<infra::MockCallback<void()>> onRestarted;
    EXPECT_CALL(reset, Config(hal::PinConfigType::output, false));
    receptor.RestartTarget([&onRestarted]()
        {
            onRestarted.callback();
        });

    EXPECT_CALL(reset, ResetConfig());
    ForwardTime(std::chrono::milliseconds(10));

    EXPECT_CALL(onRestarted, callback());
    ForwardTime(std::chrono::milliseconds(100));

    EXPECT_CALL(delegateCreator, Destructed());
    EXPECT_CALL(boot0, ResetConfig());
}

TEST_F(FirmwareReceptorResetTargetTest, reception_that_stops_before_bootloader_started_stops_delegate_once_created)
{
    ResetIntoBootloader();
    receptor.ReceptionStopped([this]()
        {
            onDone.callback();
        });

    infra::Function<void()> delegateDone;
    EXPECT_CALL(delegateCreator, Constructed());
    EXPECT_CALL(delegate, ReceptionStarted());
    EXPECT_CALL(delegate, ReceptionStopped(testing::_)).WillOnce(testing::SaveArg<0>(&delegateDone));
    ForwardTime(std::chrono::milliseconds(100));

    ExpectResetToApplication();
    delegateDone();

    ReleaseReset();
}

TEST_F(FirmwareReceptorResetTargetTest, data_received_before_bootloader_started_is_released_after_delegate_received_it)
{
    ResetIntoBootloader();

    bool released = false;
    infra::AccessedBySharedPtr access{ [&released]()
        {
            released = true;
        } };
    std::array<uint8_t, 4> data{ 1, 2, 3, 4 };
    infra::ByteInputStreamReader reader(data);
    receptor.DataReceived(access.MakeShared<infra::StreamReaderWithRewinding>(reader));

    EXPECT_CALL(delegateCreator, Constructed());
    EXPECT_CALL(delegate, ReceptionStarted());
    EXPECT_CALL(delegate, DataReceived(testing::_));
    ForwardTime(std::chrono::milliseconds(100));
    EXPECT_TRUE(released);

    EXPECT_CALL(delegateCreator, Destructed());
    EXPECT_CALL(boot0, ResetConfig());
}

TEST_F(FirmwareReceptorResetTargetTest, reception_that_stops_while_delegate_receives_saved_data_stops_delegate_once)
{
    ResetIntoBootloader();

    std::array<uint8_t, 4> data{ 1, 2, 3, 4 };
    infra::ByteInputStreamReader reader(data);
    receptor.DataReceived(infra::UnOwnedSharedPtr<infra::StreamReaderWithRewinding>(reader));

    EXPECT_CALL(delegateCreator, Constructed());
    EXPECT_CALL(delegate, ReceptionStarted());
    EXPECT_CALL(delegate, DataReceived(testing::_)).WillOnce([this](infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader)
        {
            reader = nullptr;
            receptor.ReceptionStopped([this]()
                {
                    onDone.callback();
                });
        });
    EXPECT_CALL(delegate, ReceptionStopped(testing::_));
    ForwardTime(std::chrono::milliseconds(100));

    EXPECT_CALL(delegateCreator, Destructed());
    EXPECT_CALL(boot0, ResetConfig());
}

TEST_F(FirmwareReceptorResetTargetTest, after_failure_a_reader_without_data_is_released)
{
    StartBootloader();

    EXPECT_CALL(delegateCreator, Destructed());
    receptor.Fail("NACK received");

    application::StreamReaderClaimingData reader;
    receptor.DataReceived(infra::UnOwnedSharedPtr<infra::StreamReaderWithRewinding>(reader));

    EXPECT_CALL(boot0, ResetConfig());
    EXPECT_CALL(reset, Config(hal::PinConfigType::output, false));
    receptor.ReceptionStopped([this]()
        {
            onDone.callback();
        });

    ReleaseReset();
}

TEST_F(FirmwareReceptorResetTargetTest, after_failure_data_is_discarded_and_error_is_reported)
{
    StartBootloader();

    EXPECT_CALL(delegateCreator, Destructed());
    receptor.Fail("NACK received");

    std::array<uint8_t, 4> data{ 1, 2, 3, 4 };
    infra::ByteInputStreamReader reader(data);
    receptor.DataReceived(infra::UnOwnedSharedPtr<infra::StreamReaderWithRewinding>(reader));
    EXPECT_TRUE(reader.Empty());

    EXPECT_CALL(boot0, ResetConfig());
    EXPECT_CALL(reset, Config(hal::PinConfigType::output, false));
    receptor.ReceptionStopped([this]()
        {
            onDone.callback();
        });

    ReleaseReset();
    EXPECT_EQ("NACK received", receptor.Error());
}

TEST_F(FirmwareReceptorResetTargetTest, reason_of_failure_is_kept_after_its_source_is_gone)
{
    StartBootloader();

    std::string reason = "Timeout writing memory";
    EXPECT_CALL(delegateCreator, Destructed());
    receptor.Fail(infra::BoundedConstString(reason.data(), reason.size()));
    reason.assign(reason.size(), 'x');

    EXPECT_CALL(boot0, ResetConfig());
    EXPECT_CALL(reset, Config(hal::PinConfigType::output, false));
    receptor.ReceptionStopped([this]()
        {
            onDone.callback();
        });

    ReleaseReset();
    EXPECT_EQ("Timeout writing memory", receptor.Error());
}

TEST_F(FirmwareReceptorResetTargetTest, failure_while_stopping_finishes_reception)
{
    StartBootloader();

    EXPECT_CALL(delegate, ReceptionStopped(testing::_));
    receptor.ReceptionStopped([this]()
        {
            onDone.callback();
        });

    ExpectResetToApplication();
    receptor.Fail("Timeout writing memory");

    ReleaseReset();
    EXPECT_EQ("Timeout writing memory", receptor.Error());
}

TEST_F(FirmwareReceptorResetTargetTest, error_is_cleared_on_next_reception)
{
    StartBootloader();
    EXPECT_CALL(delegateCreator, Destructed());
    receptor.Fail("NACK received");
    EXPECT_CALL(boot0, ResetConfig());
    EXPECT_CALL(reset, Config(hal::PinConfigType::output, false));
    receptor.ReceptionStopped([this]()
        {
            onDone.callback();
        });
    ReleaseReset();

    StartBootloader();
    EXPECT_EQ(std::nullopt, receptor.Error());

    EXPECT_CALL(delegateCreator, Destructed());
    EXPECT_CALL(boot0, ResetConfig());
}
