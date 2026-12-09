#include "postmaster/programmer/FirmwareReceptorToTargetFlash.hpp"
#include "infra/util/PostAssign.hpp"
#include <limits>

namespace application
{
    FirmwareReceptorToTargetFlash::FirmwareReceptorToTargetFlash(const infra::Function<void(infra::BoundedConstString reason)>& onError)
        : onError(onError)
    {}

    void FirmwareReceptorToTargetFlash::FlashAvailable(hal::Flash& flash)
    {
        writer.emplace(flash, onError);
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
        if (writer)
            writer->Flush(onDone);
        else
            onDone();
    }

    void FirmwareReceptorToTargetFlash::TryWrite()
    {
        if (writer && reader != nullptr && !writing)
        {
            auto range = reader->ExtractContiguousRange(std::numeric_limits<uint32_t>::max());

            writing = true;
            writer->Write(infra::PostAssign(address, address + range.size()), range, [this]()
                {
                    writing = false;
                    reader = nullptr;
                });
        }
    }
}
