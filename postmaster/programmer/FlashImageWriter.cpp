#include "postmaster/programmer/FlashImageWriter.hpp"
#include <algorithm>

namespace application
{
    FlashImageWriter::FlashImageWriter(hal::Flash& flash, const infra::Function<void(infra::BoundedConstString reason)>& onError)
        : flash(flash)
        , onError(onError)
    {}

    void FlashImageWriter::Write(uint32_t address, infra::ConstByteRange data, const infra::Function<void()>& onDone)
    {
        if (address < this->address)
            onError("Image is not in increasing order of address");
        else if (address > flash.TotalSize() || data.size() > flash.TotalSize() - address)
            onError("Image does not fit in flash");
        else
        {
            this->address = address;
            this->data = data;
            this->onDone = onDone;
            Continue();
        }
    }

    void FlashImageWriter::Flush(const infra::Function<void()>& onDone)
    {
        this->onDone = onDone;

        if (blockAddress)
            WriteBlock();
        else
            this->onDone();
    }

    void FlashImageWriter::Continue()
    {
        while (!data.empty())
        {
            auto start = address - address % blockSize;

            if (blockAddress && *blockAddress != start)
            {
                WriteBlock();
                return;
            }

            if (!blockAddress)
            {
                blockAddress = start;
                block.fill(0xff);
            }

            auto offset = address - start;
            auto size = std::min<std::size_t>(data.size(), blockSize - offset);
            std::copy(data.begin(), data.begin() + size, block.begin() + offset);
            data.pop_front(size);
            address += size;

            if (offset + size == blockSize)
            {
                WriteBlock();
                return;
            }
        }

        onDone();
    }

    void FlashImageWriter::WriteBlock()
    {
        auto sector = flash.SectorOfAddress(*blockAddress);

        if (sector != erasedSector)
        {
            erasedSector = sector;
            flash.EraseSector(sector, [this]()
                {
                    WriteBlock();
                });
        }
        else
            flash.WriteBuffer(block, *blockAddress, [this]()
                {
                    blockAddress = std::nullopt;
                    Continue();
                });
    }
}
