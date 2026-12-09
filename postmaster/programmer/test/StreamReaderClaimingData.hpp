#ifndef POSTMASTER_PROGRAMMER_STREAM_READER_CLAIMING_DATA_HPP
#define POSTMASTER_PROGRAMMER_STREAM_READER_CLAIMING_DATA_HPP

#include "infra/stream/InputStream.hpp"

namespace application
{
    // Like the reader of a network connection that received more data after the reader was created: it is not empty,
    // but yields no data
    class StreamReaderClaimingData
        : public infra::StreamReaderWithRewinding
    {
    public:
        void Extract(infra::ByteRange range, infra::StreamErrorPolicy& errorPolicy) override
        {}

        uint8_t Peek(infra::StreamErrorPolicy& errorPolicy) override
        {
            return 0;
        }

        infra::ConstByteRange ExtractContiguousRange(std::size_t max) override
        {
            return {};
        }

        infra::ConstByteRange PeekContiguousRange(std::size_t start) override
        {
            return {};
        }

        bool Empty() const override
        {
            return false;
        }

        std::size_t Available() const override
        {
            return 1;
        }

        std::size_t ConstructSaveMarker() const override
        {
            return 0;
        }

        void Rewind(std::size_t marker) override
        {}
    };
}

#endif
