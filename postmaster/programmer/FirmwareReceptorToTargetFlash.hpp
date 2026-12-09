#ifndef POSTMASTER_PROGRAMMER_FIRMWARE_RECEPTOR_TO_TARGET_FLASH_HPP
#define POSTMASTER_PROGRAMMER_FIRMWARE_RECEPTOR_TO_TARGET_FLASH_HPP

#include "postmaster/programmer/FirmwareReceptor.hpp"
#include "postmaster/programmer/FlashImageWriter.hpp"
#include <optional>

namespace application
{
    class FirmwareReceptorToTargetFlash
        : public FirmwareReceptor
    {
    public:
        explicit FirmwareReceptorToTargetFlash(const infra::Function<void(infra::BoundedConstString reason)>& onError);

        // Data is held until the flash of the target is available
        void FlashAvailable(hal::Flash& flash);

        void ReceptionStarted() override;
        void DataReceived(infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader) override;
        void ReceptionStopped(const infra::Function<void()>& onDone) override;

    private:
        void TryWrite();

    private:
        infra::Function<void(infra::BoundedConstString reason)> onError;
        std::optional<FlashImageWriter> writer;
        infra::SharedPtr<infra::StreamReaderWithRewinding> reader;
        uint32_t address = 0;
        bool writing = false;
    };
}

#endif
