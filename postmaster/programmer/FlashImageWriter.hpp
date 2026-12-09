#ifndef POSTMASTER_PROGRAMMER_FLASH_IMAGE_WRITER_HPP
#define POSTMASTER_PROGRAMMER_FLASH_IMAGE_WRITER_HPP

#include "hal/interfaces/Flash.hpp"
#include "infra/util/AutoResetFunction.hpp"
#include "infra/util/BoundedString.hpp"
#include <array>
#include <optional>

namespace application
{
    // Writes the parts of an image in increasing order of address. A sector is erased when the image first writes to it,
    // so sectors outside of the image keep their contents. Data is written in aligned blocks, in which gaps between parts are 0xff.
    class FlashImageWriter
    {
    public:
        static constexpr std::size_t blockSize = 256;

        FlashImageWriter(hal::Flash& flash, const infra::Function<void(infra::BoundedConstString reason)>& onError);

        void Write(uint32_t address, infra::ConstByteRange data, const infra::Function<void()>& onDone);
        void Flush(const infra::Function<void()>& onDone);

    private:
        void Continue();
        void WriteBlock();

    private:
        hal::Flash& flash;
        infra::Function<void(infra::BoundedConstString reason)> onError;

        std::array<uint8_t, blockSize> block;
        std::optional<uint32_t> blockAddress;
        std::optional<uint32_t> erasedSector;

        uint32_t address = 0;
        infra::ConstByteRange data;
        infra::AutoResetFunction<void()> onDone;
    };
}

#endif
