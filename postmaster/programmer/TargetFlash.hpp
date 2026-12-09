#ifndef POSTMASTER_PROGRAMMER_TARGET_FLASH_HPP
#define POSTMASTER_PROGRAMMER_TARGET_FLASH_HPP

#include "services/st_util/FlashOnStBootloaderCommunicator.hpp"
#include <array>
#include <optional>

namespace application
{
    // The flash of an STM32 target, accessed through the target's bootloader
    class TargetFlash
    {
    public:
        // Returns nullptr when the product ID, as reported by the bootloader, is not supported
        hal::Flash* Create(uint16_t productId, services::StBootloaderCommunicator& communicator);

    private:
        std::array<uint32_t, 12> sectorsStm32f76x{ 0x8000, 0x8000, 0x8000, 0x8000, 0x20000, 0x40000, 0x40000, 0x40000, 0x40000, 0x40000, 0x40000, 0x40000 };
        std::optional<services::FlashHeterogeneousOnStBootloaderCommunicator> stm32f76x;
        std::optional<services::FlashHomogeneousOnStBootloaderCommunicator> stm32wb5x;
    };
}

#endif
