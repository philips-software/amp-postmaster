#include "postmaster/programmer/FirmwareReceptorToTargetFlash.hpp"
#include "infra/util/PostAssign.hpp"
#include <limits>
#include <utility>

namespace application
{
    FirmwareReceptorToTargetFlash::FirmwareReceptorToTargetFlash(std::optional<uint32_t> binaryStartAddress, const infra::Function<void(infra::BoundedConstString reason)>& onError)
        : onError(onError)
        , format(binaryStartAddress ? Format::binary : Format::unknown)
        , binaryAddress(binaryStartAddress.value_or(flashStart))
    {}

    void FirmwareReceptorToTargetFlash::FlashAvailable(hal::Flash& flash)
    {
        writer.emplace(flash, [this](infra::BoundedConstString reason)
            {
                Fail(reason);
            });
        TryWrite();
    }

    void FirmwareReceptorToTargetFlash::ReceptionStarted()
    {}

    void FirmwareReceptorToTargetFlash::DataReceived(infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader)
    {
        this->reader = std::move(reader);
        TryWrite();
    }

    void FirmwareReceptorToTargetFlash::ReceptionStopped(const infra::Function<void()>& onDone)
    {
        if (format == Format::intelHex && !intelHexParser.EndOfFile())
            Fail("Intel HEX image is incomplete");
        else if (writer)
            writer->Flush(onDone);
        else
            onDone();
    }

    // Writes that complete immediately continue this loop instead of nesting calls, which would exhaust the stack
    void FirmwareReceptorToTargetFlash::TryWrite()
    {
        if (processing)
            return;

        processing = true;

        while (writer && reader != nullptr && !writing && !failed)
        {
            if (pending.empty())
            {
                // A reader may claim to have data, yet not yield it; the next reader then contains that data
                pending = reader->ExtractContiguousRange(std::numeric_limits<uint32_t>::max());
                if (pending.empty())
                {
                    reader = nullptr;
                    continue;
                }
            }

            if (format == Format::unknown)
                format = pending.front() == ':' ? Format::intelHex : Format::binary;

            if (format == Format::binary)
                WriteBinary();
            else
                WriteIntelHex();
        }

        processing = false;
    }

    void FirmwareReceptorToTargetFlash::WriteBinary()
    {
        auto data = std::exchange(pending, infra::ConstByteRange());
        Write(infra::PostAssign(binaryAddress, binaryAddress + data.size()), data);
    }

    void FirmwareReceptorToTargetFlash::WriteIntelHex()
    {
        while (!pending.empty() && !writing && !failed)
        {
            auto c = static_cast<char>(pending.front());
            pending.pop_front();

            if (intelHexParser.Feed(c))
                Write(intelHexParser.Address(), intelHexParser.Data());
            else if (intelHexParser.Error())
                Fail(*intelHexParser.Error());
        }
    }

    void FirmwareReceptorToTargetFlash::Write(uint32_t address, infra::ConstByteRange data)
    {
        if (address < flashStart)
            Fail("Image does not fit in flash");
        else
        {
            writing = true;
            writer->Write(address - flashStart, data, [this]()
                {
                    writing = false;
                    TryWrite();
                });
        }
    }

    void FirmwareReceptorToTargetFlash::Fail(infra::BoundedConstString reason)
    {
        failed = true;
        onError(reason);
    }
}
