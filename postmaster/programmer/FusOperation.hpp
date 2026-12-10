#ifndef POSTMASTER_PROGRAMMER_FUS_OPERATION_HPP
#define POSTMASTER_PROGRAMMER_FUS_OPERATION_HPP

#include "infra/timer/Timer.hpp"
#include "infra/util/Function.hpp"
#include "postmaster/programmer/BootloaderConnector.hpp"
#include "postmaster/programmer/FirmwareReceptor.hpp"
#include <array>

namespace application
{
    // Executes a command of the firmware upgrade service (FUS) of an STM32WB target through the target's bootloader, see
    // ST's AN5185. The target restarts during the command; after each restart, the operation synchronizes with the bootloader again.
    class FusOperation
        : public FirmwareReceptor
    {
    public:
        enum class Command
        {
            deleteWirelessStack,
            upgradeWirelessStack,
            startWirelessStack
        };

        FusOperation(Command command, BootloaderConnector& connector, const infra::Function<void(infra::BoundedConstString reason)>& onError);

        // Implementation of FirmwareReceptor. Any data is discarded; the command executes when data is first received, and the
        // reader of that data is held until the command is done. That keeps the request open, so that its connection remains
        // available for the response, or the request is closed when its connection closes.
        void ReceptionStarted() override;
        void DataReceived(infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader) override;
        void ReceptionStopped(const infra::Function<void()>& onDone) override;

    private:
        enum class Step
        {
            connecting,
            activating,
            executing
        };

        void Connect(uint32_t attempts, const infra::Function<void()>& onConnected);
        void TryConnect();
        void OnCommunicatorError(infra::BoundedConstString reason);
        void NoResponse();
        void ReadFailure();
        void GetState(const infra::Function<void(uint8_t state, uint8_t error)>& onState);
        void Start();
        void Activate();
        void Execute();
        void WaitForCompletion();
        void Done();
        void Fail(infra::BoundedConstString reason);

    private:
        Command command;
        BootloaderConnector& connector;
        infra::Function<void(infra::BoundedConstString reason)> onError;
        infra::SharedPtr<infra::StreamReaderWithRewinding> reader;

        Step step = Step::connecting;
        bool started = false;
        bool activated = false;
        bool earlierResultRead = false;
        bool bootloaderResponded = false;
        bool awaitingRestartAfterCommand = false;
        uint32_t remainingAttempts = 0;
        infra::Function<void()> onConnected;
        infra::Function<void(uint8_t state, uint8_t error)> onState;
        infra::TimerSingleShot retryTimer;

        std::array<uint8_t, 8> dataStorage{};
        std::array<uint8_t, 8> statusStorage{};
        infra::ByteRange data;
        infra::ByteRange status;
    };
}

#endif
