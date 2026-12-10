#include "infra/stream/ByteInputStream.hpp"
#include "infra/timer/test_helper/ClockFixture.hpp"
#include "infra/util/test_helper/MockCallback.hpp"
#include "postmaster/programmer/FusOperation.hpp"
#include "services/st_util/test_doubles/StBootloaderCommunicatorMock.hpp"
#include "gmock/gmock.h"
#include <algorithm>
#include <vector>

namespace
{
    class BootloaderConnectorMock
        : public application::BootloaderConnector
    {
    public:
        MOCK_METHOD(void, Connect, (const infra::Function<void()>& onConnected, const infra::Function<void(infra::BoundedConstString reason)>& onError), (override));
        MOCK_METHOD(services::StBootloaderCommunicator&, Communicator, (), (override));
        MOCK_METHOD(void, RestartTarget, (const infra::Function<void()>& onRestarted), (override));
    };

    using Command = application::FusOperation::Command;

    constexpr uint16_t getStateOpcode = 0x54;
    constexpr uint16_t deleteOpcode = 0x52;
    constexpr uint16_t upgradeOpcode = 0x53;
    constexpr uint16_t startOpcode = 0x5a;
}

class FusOperationTest
    : public testing::Test
    , public infra::ClockFixture
{
public:
    FusOperationTest()
    {
        EXPECT_CALL(connector, Communicator()).WillRepeatedly(testing::ReturnRef(communicator));
    }

    void Create(Command command)
    {
        operation.emplace(command, connector, [this](infra::BoundedConstString reason)
            {
                onError.callback(reason);
            });
        operation->ReceptionStarted();
    }

    void ExpectConnect()
    {
        EXPECT_CALL(connector, Connect(testing::_, testing::_)).WillOnce(testing::DoAll(testing::SaveArg<0>(&onConnected), testing::SaveArg<1>(&onCommunicatorError)));
    }

    void ReceiveRequest()
    {
        ExpectConnect();
        operation->DataReceived(access.MakeShared<infra::StreamReaderWithRewinding>(requestReader));
        EXPECT_FALSE(released);
    }

    void ExpectReceptionStops()
    {
        EXPECT_TRUE(released);

        EXPECT_CALL(onDone, callback());
        operation->ReceptionStopped([this]()
            {
                onDone.callback();
            });
    }

    void Connected()
    {
        auto connected = onConnected;
        connected();
    }

    void CommunicatorFails(infra::BoundedConstString reason)
    {
        auto failed = onCommunicatorError;
        failed(reason);
    }

    void ExpectGetState()
    {
        EXPECT_CALL(communicator, Special(getStateOpcode, testing::_, testing::_, testing::_, testing::_)).WillOnce([this](uint16_t, infra::ConstByteRange, infra::ByteRange& rxData, infra::ByteRange&, const infra::Function<void()>& onDone)
            {
                received = &rxData;
                onCommandDone = onDone;
            });
    }

    void ExpectCommand(uint16_t opcode)
    {
        EXPECT_CALL(communicator, ExtendedSpecial(opcode, testing::_, testing::_, testing::_, testing::_)).WillOnce([this](uint16_t, infra::ConstByteRange, infra::ConstByteRange, infra::ByteRange& rxStatus, const infra::Function<void()>& onDone)
            {
                received = &rxStatus;
                onCommandDone = onDone;
            });
    }

    void Answer(const std::vector<uint8_t>& answer)
    {
        std::copy(answer.begin(), answer.end(), received->begin());
        received->shrink_from_back_to(answer.size());

        auto done = onCommandDone;
        done();
    }

    void StateReceived(uint8_t state, uint8_t error)
    {
        Answer({ 0, state, error });
    }

    void ConnectAndExpectState()
    {
        ExpectGetState();
        Connected();
    }

    // FUS runs when the request is received, after which the command is accepted and the target restarts
    void ExecuteOnIdleFus(Command command, uint16_t opcode)
    {
        Create(command);
        ReceiveRequest();
        ConnectAndExpectState();

        ExpectCommand(opcode);
        StateReceived(0x00, 0x00);

        ExpectConnect();
        Answer({ 0, 0 });
    }

    // After 10 attempts to synchronize, the target is restarted to read why FUS did not restart it
    void ExpectNoRestartAfterCommand()
    {
        for (int attempt = 1; attempt != 10; ++attempt)
        {
            CommunicatorFails("NACK received");
            ExpectConnect();
            ForwardTime(std::chrono::milliseconds(250));
        }

        infra::Function<void()> onRestarted;
        EXPECT_CALL(connector, RestartTarget(testing::_)).WillOnce(testing::SaveArg<0>(&onRestarted));
        CommunicatorFails("NACK received");

        ExpectConnect();
        onRestarted();
    }

    std::array<uint8_t, 2> requestData{ 1, 2 };
    infra::ByteInputStreamReader requestReader{ requestData };
    bool released = false;
    infra::AccessedBySharedPtr access{ [this]()
        {
            released = true;
        } };

    testing::StrictMock<services::StBootloaderCommunicatorMock> communicator;
    testing::StrictMock<BootloaderConnectorMock> connector;
    testing::StrictMock<infra::MockCallback<void()>> onDone;
    testing::StrictMock<infra::MockCallback<void(infra::BoundedConstString)>> onError;
    std::optional<application::FusOperation> operation;

    infra::Function<void()> onConnected;
    infra::Function<void(infra::BoundedConstString reason)> onCommunicatorError;
    infra::ByteRange* received = nullptr;
    infra::Function<void()> onCommandDone;
};

TEST_F(FusOperationTest, request_is_discarded_and_held_until_command_is_done)
{
    Create(Command::startWirelessStack);
    ReceiveRequest();
    EXPECT_TRUE(requestReader.Empty());

    ConnectAndExpectState();
    StateReceived(0xff, 0xfe);

    ExpectReceptionStops();
}

TEST_F(FusOperationTest, further_data_is_discarded)
{
    Create(Command::startWirelessStack);
    ReceiveRequest();

    bool furtherReleased = false;
    infra::AccessedBySharedPtr furtherAccess{ [&furtherReleased]()
        {
            furtherReleased = true;
        } };
    std::array<uint8_t, 2> data{ 3, 4 };
    infra::ByteInputStreamReader reader(data);
    operation->DataReceived(furtherAccess.MakeShared<infra::StreamReaderWithRewinding>(reader));

    EXPECT_TRUE(furtherReleased);
    EXPECT_TRUE(reader.Empty());
    EXPECT_FALSE(released);
}

TEST_F(FusOperationTest, start_starts_the_wireless_stack_when_fus_runs)
{
    ExecuteOnIdleFus(Command::startWirelessStack, startOpcode);
    ConnectAndExpectState();
    StateReceived(0xff, 0xfe);

    ExpectReceptionStops();
}

TEST_F(FusOperationTest, start_fails_when_fus_keeps_running)
{
    ExecuteOnIdleFus(Command::startWirelessStack, startOpcode);
    ConnectAndExpectState();

    EXPECT_CALL(onError, callback(infra::BoundedConstString("FUS: operation failed")));
    StateReceived(0x00, 0x00);
    EXPECT_TRUE(released);
}

TEST_F(FusOperationTest, delete_first_makes_the_target_restart_with_fus)
{
    Create(Command::deleteWirelessStack);
    ReceiveRequest();
    ConnectAndExpectState();

    ExpectGetState();
    StateReceived(0xff, 0xfe);

    ExpectConnect();
    CommunicatorFails("Timeout special command");

    ConnectAndExpectState();
    ExpectCommand(deleteOpcode);
    StateReceived(0x00, 0x00);

    ExpectConnect();
    Answer({ 0, 0 });
    ConnectAndExpectState();
    StateReceived(0x00, 0x00);

    ExpectReceptionStops();
}

TEST_F(FusOperationTest, command_fails_when_target_does_not_restart_with_fus)
{
    Create(Command::deleteWirelessStack);
    ReceiveRequest();
    ConnectAndExpectState();

    ExpectGetState();
    StateReceived(0xff, 0xfe);

    ExpectGetState();
    StateReceived(0xff, 0xfe);

    EXPECT_CALL(onError, callback(infra::BoundedConstString("FUS: does not start")));
    StateReceived(0xff, 0xfe);
    EXPECT_TRUE(released);
}

TEST_F(FusOperationTest, delete_without_installed_wireless_stack_is_done)
{
    ExecuteOnIdleFus(Command::deleteWirelessStack, deleteOpcode);
    ConnectAndExpectState();
    StateReceived(0x31, 0x01);

    ExpectReceptionStops();
}

TEST_F(FusOperationTest, failure_of_earlier_command_is_read_before_command_executes)
{
    Create(Command::deleteWirelessStack);
    ReceiveRequest();
    ConnectAndExpectState();

    ExpectGetState();
    StateReceived(0x32, 0x01);

    ExpectCommand(deleteOpcode);
    StateReceived(0x00, 0x00);
}

TEST_F(FusOperationTest, upgrade_waits_while_fus_is_busy)
{
    ExecuteOnIdleFus(Command::upgradeWirelessStack, upgradeOpcode);
    ConnectAndExpectState();

    ExpectConnect();
    StateReceived(0x10, 0x00);
    ConnectAndExpectState();
    StateReceived(0xff, 0xfe);

    ExpectReceptionStops();
}

TEST_F(FusOperationTest, upgrade_of_fus_is_done_when_fus_is_idle)
{
    ExecuteOnIdleFus(Command::upgradeWirelessStack, upgradeOpcode);
    ConnectAndExpectState();
    StateReceived(0x00, 0x00);

    ExpectReceptionStops();
}

TEST_F(FusOperationTest, upgrade_reports_error_of_fus)
{
    ExecuteOnIdleFus(Command::upgradeWirelessStack, upgradeOpcode);
    ConnectAndExpectState();

    EXPECT_CALL(onError, callback(infra::BoundedConstString("FUS: image not authentic")));
    StateReceived(0xff, 0x03);
}

TEST_F(FusOperationTest, ongoing_state_with_error_ends_command)
{
    ExecuteOnIdleFus(Command::upgradeWirelessStack, upgradeOpcode);
    ConnectAndExpectState();

    EXPECT_CALL(onError, callback(infra::BoundedConstString("FUS: image not found")));
    StateReceived(0x10, 0x01);
}

TEST_F(FusOperationTest, rejected_command_fails)
{
    Create(Command::upgradeWirelessStack);
    ReceiveRequest();
    ConnectAndExpectState();

    ExpectCommand(upgradeOpcode);
    StateReceived(0x00, 0x00);

    EXPECT_CALL(onError, callback(infra::BoundedConstString("FUS: command rejected")));
    Answer({ 0x01, 0x00 });
}

TEST_F(FusOperationTest, incomplete_state_fails)
{
    Create(Command::upgradeWirelessStack);
    ReceiveRequest();
    ConnectAndExpectState();

    EXPECT_CALL(onError, callback(infra::BoundedConstString("FUS: unexpected state")));
    Answer({ 0x00 });
}

TEST_F(FusOperationTest, error_of_communicator_fails)
{
    Create(Command::upgradeWirelessStack);
    ReceiveRequest();
    ConnectAndExpectState();

    EXPECT_CALL(onError, callback(infra::BoundedConstString("Timeout special command")));
    CommunicatorFails("Timeout special command");
}

TEST_F(FusOperationTest, first_connection_is_not_retried)
{
    Create(Command::upgradeWirelessStack);
    ReceiveRequest();

    EXPECT_CALL(onError, callback(infra::BoundedConstString("Bootloader of the target does not respond")));
    CommunicatorFails("Timeout waiting for bootloader initialization");
    EXPECT_TRUE(released);
}

TEST_F(FusOperationTest, connection_after_restart_is_retried)
{
    ExecuteOnIdleFus(Command::deleteWirelessStack, deleteOpcode);
    CommunicatorFails("NACK received");

    ExpectConnect();
    ForwardTime(std::chrono::milliseconds(250));
    ConnectAndExpectState();
    StateReceived(0x00, 0x00);

    ExpectReceptionStops();
}

TEST_F(FusOperationTest, start_without_wireless_stack_reports_that_after_restarting_the_target)
{
    ExecuteOnIdleFus(Command::startWirelessStack, startOpcode);
    ExpectNoRestartAfterCommand();
    ConnectAndExpectState();

    EXPECT_CALL(onError, callback(infra::BoundedConstString("FUS: no wireless stack to start")));
    StateReceived(0x32, 0x01);
    EXPECT_TRUE(released);
}

TEST_F(FusOperationTest, upgrade_without_image_reports_that_after_restarting_the_target)
{
    ExecuteOnIdleFus(Command::upgradeWirelessStack, upgradeOpcode);
    ExpectNoRestartAfterCommand();
    ConnectAndExpectState();

    EXPECT_CALL(onError, callback(infra::BoundedConstString("FUS: image not found")));
    StateReceived(0x10, 0x01);
}

TEST_F(FusOperationTest, target_that_does_not_restart_after_command_and_without_reason_fails)
{
    ExecuteOnIdleFus(Command::upgradeWirelessStack, upgradeOpcode);
    ExpectNoRestartAfterCommand();
    ConnectAndExpectState();

    EXPECT_CALL(onError, callback(infra::BoundedConstString("FUS: target does not restart")));
    StateReceived(0x00, 0x00);
}

TEST_F(FusOperationTest, target_that_does_not_restart_when_upgrade_is_done_fails_after_60_attempts)
{
    ExecuteOnIdleFus(Command::upgradeWirelessStack, upgradeOpcode);
    ConnectAndExpectState();
    ExpectConnect();
    StateReceived(0x10, 0x00);

    for (int attempt = 1; attempt != 60; ++attempt)
    {
        CommunicatorFails("Timeout waiting for bootloader initialization");
        ExpectConnect();
        ForwardTime(std::chrono::milliseconds(250));
    }

    EXPECT_CALL(onError, callback(infra::BoundedConstString("FUS: target does not restart")));
    CommunicatorFails("Timeout waiting for bootloader initialization");
}
