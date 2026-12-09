#ifndef POSTMASTER_PROGRAMMER_FIRMWARE_RECEPTOR_TO_TARGET_FLASH_HPP
#define POSTMASTER_PROGRAMMER_FIRMWARE_RECEPTOR_TO_TARGET_FLASH_HPP

#include "postmaster/programmer/FirmwareReceptor.hpp"
#include "postmaster/programmer/FlashImageWriter.hpp"
#include "postmaster/programmer/IntelHexParser.hpp"
#include <optional>

namespace application
{
    // Receives an Intel HEX image when the data starts with ':' and no start address is given; otherwise a binary image
    class FirmwareReceptorToTargetFlash
        : public FirmwareReceptor
    {
    public:
        static constexpr uint32_t flashStart = 0x08000000;

        FirmwareReceptorToTargetFlash(std::optional<uint32_t> binaryStartAddress, const infra::Function<void(infra::BoundedConstString reason)>& onError);

        // Data is held until the flash of the target is available
        void FlashAvailable(hal::Flash& flash);

        void ReceptionStarted() override;
        void DataReceived(infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader) override;
        void ReceptionStopped(const infra::Function<void()>& onDone) override;

    private:
        enum class Format
        {
            unknown,
            binary,
            intelHex
        };

        void TryWrite();
        void WriteBinary();
        void WriteIntelHex();
        void Write(uint32_t address, infra::ConstByteRange data);
        void Fail(infra::BoundedConstString reason);

    private:
        infra::Function<void(infra::BoundedConstString reason)> onError;
        std::optional<FlashImageWriter> writer;
        infra::SharedPtr<infra::StreamReaderWithRewinding> reader;
        infra::ConstByteRange pending;
        Format format;
        uint32_t binaryAddress;
        IntelHexParser intelHexParser;
        bool writing = false;
        bool processing = false;
        bool failed = false;
    };
}

#endif
