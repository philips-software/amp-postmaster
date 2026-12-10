#include "postmaster/programmer/FusOperation.hpp"
#include <algorithm>
#include <limits>

namespace application
{
    namespace
    {
        constexpr uint16_t getStateOpcode = 0x54;
        constexpr std::array<uint16_t, 3> commandOpcodes{ 0x52, 0x53, 0x5a };

        constexpr uint8_t stateIdle = 0x00;
        constexpr uint8_t stateError = 0xff;
        constexpr uint8_t errorNone = 0x00;
        constexpr uint8_t errorImageNotFound = 0x01;
        constexpr uint8_t errorNotRunning = 0xfe;

        // While the target restarts, its bootloader ignores or rejects the synchronization; each attempt takes up to a second.
        // FUS restarts the target within two seconds after accepting a command that it can execute, and again when an upgrade is done.
        constexpr uint32_t attemptsUntilRestart = 10;
        constexpr uint32_t attemptsUntilDone = 60;

        // In these states, FUS upgrades the wireless stack or itself, or executes a service. With an error, the state reports the
        // failure of the last command, after which FUS is idle again.
        bool Ongoing(uint8_t state)
        {
            return state >= 0x10 && state <= 0x3f;
        }

        // When FUS does not run, the wireless stack answers FUS_GET_STATE
        bool WirelessStackRunning(uint8_t state, uint8_t error)
        {
            return state == stateError && error == errorNotRunning;
        }

        bool Succeeded(FusOperation::Command command, uint8_t state, uint8_t error)
        {
            switch (command)
            {
                case FusOperation::Command::deleteWirelessStack:
                    // Without a wireless stack, there is nothing to delete
                    return (state == stateIdle && error == errorNone) || error == errorImageNotFound;
                case FusOperation::Command::upgradeWirelessStack:
                    // After an upgrade of the wireless stack, the wireless stack runs; after an upgrade of FUS, FUS runs
                    return (state == stateIdle && error == errorNone) || WirelessStackRunning(state, error);
                default:
                    return WirelessStackRunning(state, error);
            }
        }

        infra::BoundedConstString ErrorReason(FusOperation::Command command, uint8_t error)
        {
            if (command == FusOperation::Command::startWirelessStack && error == errorImageNotFound)
                return "FUS: no wireless stack to start";

            switch (error)
            {
                case 0x01:
                    return "FUS: image not found";
                case 0x02:
                    return "FUS: image corrupt";
                case 0x03:
                    return "FUS: image not authentic";
                case 0x04:
                    return "FUS: not enough space for the image";
                case 0x11:
                    return "FUS: image older than the installed one";
                default:
                    return "FUS: operation failed";
            }
        }
    }

    FusOperation::FusOperation(Command command, BootloaderConnector& connector, const infra::Function<void(infra::BoundedConstString reason)>& onError)
        : command(command)
        , connector(connector)
        , onError(onError)
    {}

    void FusOperation::ReceptionStarted()
    {}

    void FusOperation::DataReceived(infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader)
    {
        auto received = std::move(reader);

        while (!received->ExtractContiguousRange(std::numeric_limits<uint32_t>::max()).empty())
        {
        }

        if (!started)
        {
            started = true;
            this->reader = std::move(received);

            // The target was reset into its bootloader before the reception started, so its bootloader responds at once
            Connect(1, [this]()
                {
                    Start();
                });
        }
    }

    void FusOperation::ReceptionStopped(const infra::Function<void()>& onDone)
    {
        // The reception stops only after the command released the reader
        onDone();
    }

    void FusOperation::Connect(uint32_t attempts, const infra::Function<void()>& onConnected)
    {
        this->onConnected = onConnected;
        remainingAttempts = attempts;
        TryConnect();
    }

    void FusOperation::TryConnect()
    {
        step = Step::connecting;
        --remainingAttempts;
        connector.Connect(
            [this]()
            {
                bootloaderResponded = true;
                auto connected = onConnected;
                connected();
            },
            [this](infra::BoundedConstString reason)
            {
                OnCommunicatorError(reason);
            });
    }

    void FusOperation::OnCommunicatorError(infra::BoundedConstString reason)
    {
        if (step == Step::connecting && remainingAttempts == 0)
            NoResponse();
        else if (step == Step::connecting)
            retryTimer.Start(std::chrono::milliseconds(250), [this]()
                {
                    TryConnect();
                });
        else if (step == Step::activating)
            Connect(attemptsUntilRestart, [this]()
                {
                    Start();
                });
        else
            Fail(reason);
    }

    void FusOperation::NoResponse()
    {
        if (!bootloaderResponded)
            Fail("Bootloader of the target does not respond");
        else if (awaitingRestartAfterCommand)
        {
            // A command that FUS cannot execute does not restart the target; after a restart, FUS reports why
            awaitingRestartAfterCommand = false;
            connector.RestartTarget([this]()
                {
                    Connect(1, [this]()
                        {
                            ReadFailure();
                        });
                });
        }
        else
            Fail("FUS: target does not restart");
    }

    void FusOperation::ReadFailure()
    {
        step = Step::executing;
        GetState([this](uint8_t state, uint8_t error)
            {
                if (!Ongoing(state) || error == errorNone)
                    Fail("FUS: target does not restart");
                else if (Succeeded(command, state, error))
                    Done();
                else
                    Fail(ErrorReason(command, error));
            });
    }

    void FusOperation::GetState(const infra::Function<void(uint8_t state, uint8_t error)>& onState)
    {
        this->onState = onState;
        data = infra::MakeByteRange(dataStorage);
        status = infra::MakeByteRange(statusStorage);
        connector.Communicator().Special(getStateOpcode, infra::ConstByteRange(), data, status, [this]()
            {
                auto stateReceived = this->onState;

                if (data.size() < 3)
                    Fail("FUS: unexpected state");
                else
                    stateReceived(data[1], data[2]);
            });
    }

    void FusOperation::Start()
    {
        step = Step::executing;
        GetState([this](uint8_t state, uint8_t error)
            {
                if (Ongoing(state) && error != errorNone && !earlierResultRead)
                {
                    // FUS reports the failure of an earlier command once; only then it accepts a new command
                    earlierResultRead = true;
                    Start();
                }
                else if (!WirelessStackRunning(state, error))
                    Execute();
                else if (command == Command::startWirelessStack)
                    Done();
                else if (activated)
                    Fail("FUS: does not start");
                else
                    Activate();
            });
    }

    // While the wireless stack runs, a second FUS_GET_STATE makes the target restart with FUS instead of answering
    void FusOperation::Activate()
    {
        activated = true;
        step = Step::activating;
        GetState([this](uint8_t, uint8_t)
            {
                Start();
            });
    }

    void FusOperation::Execute()
    {
        status = infra::MakeByteRange(statusStorage);
        connector.Communicator().ExtendedSpecial(commandOpcodes[static_cast<std::size_t>(command)], infra::ConstByteRange(), infra::ConstByteRange(), status, [this]()
            {
                if (std::any_of(status.begin(), status.end(), [](uint8_t byte)
                        {
                            return byte != 0;
                        }))
                    Fail("FUS: command rejected");
                else
                {
                    awaitingRestartAfterCommand = true;
                    Connect(attemptsUntilRestart, [this]()
                        {
                            WaitForCompletion();
                        });
                }
            });
    }

    void FusOperation::WaitForCompletion()
    {
        step = Step::executing;
        awaitingRestartAfterCommand = false;
        GetState([this](uint8_t state, uint8_t error)
            {
                if (Ongoing(state) && error == errorNone)
                    Connect(attemptsUntilDone, [this]()
                        {
                            WaitForCompletion();
                        });
                else if (Succeeded(command, state, error))
                    Done();
                else
                    Fail(ErrorReason(command, error));
            });
    }

    void FusOperation::Done()
    {
        reader = nullptr;
    }

    void FusOperation::Fail(infra::BoundedConstString reason)
    {
        onError(reason);
        reader = nullptr;
    }
}
