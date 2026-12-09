#include "postmaster/programmer/IntelHexParser.hpp"

namespace application
{
    namespace
    {
        // Byte count, two address bytes, record type and checksum
        constexpr std::size_t recordOverhead = 5;

        const infra::BoundedConstString invalidImage = "Invalid Intel HEX image";

        enum class RecordType : uint8_t
        {
            data = 0,
            endOfFile = 1,
            extendedSegmentAddress = 2,
            startSegmentAddress = 3,
            extendedLinearAddress = 4,
            startLinearAddress = 5
        };

        std::optional<uint8_t> HexValue(char c)
        {
            if (c >= '0' && c <= '9')
                return c - '0';
            if (c >= 'a' && c <= 'f')
                return c - 'a' + 10;
            if (c >= 'A' && c <= 'F')
                return c - 'A' + 10;
            return std::nullopt;
        }
    }

    bool IntelHexParser::Feed(char c)
    {
        if (error)
            return false;

        if (inRecord)
            return AddCharacter(c);

        if (c == ':' && !endOfFile)
        {
            inRecord = true;
            record.clear();
        }
        else if (c != '\r' && c != '\n')
            error = invalidImage;

        return false;
    }

    std::optional<infra::BoundedConstString> IntelHexParser::Error() const
    {
        return error;
    }

    bool IntelHexParser::EndOfFile() const
    {
        return endOfFile;
    }

    uint32_t IntelHexParser::Address() const
    {
        return address;
    }

    infra::ConstByteRange IntelHexParser::Data() const
    {
        return infra::ConstByteRange(record.begin() + 4, record.begin() + 4 + record[0]);
    }

    bool IntelHexParser::AddCharacter(char c)
    {
        auto value = HexValue(c);
        if (!value)
        {
            error = invalidImage;
            return false;
        }

        if (!highNibble)
        {
            highNibble = value;
            return false;
        }

        record.push_back(static_cast<uint8_t>(*highNibble << 4 | *value));
        highNibble = std::nullopt;

        if (record.size() < recordOverhead || record.size() < recordOverhead + record[0])
            return false;

        inRecord = false;
        return ProcessRecord();
    }

    bool IntelHexParser::ProcessRecord()
    {
        uint8_t checksum = 0;
        for (auto byte : record)
            checksum += byte;

        if (checksum != 0)
        {
            error = infra::BoundedConstString("Intel HEX checksum error");
            return false;
        }

        auto type = static_cast<RecordType>(record[3]);
        auto data = Data();

        if ((type == RecordType::extendedSegmentAddress || type == RecordType::extendedLinearAddress) && data.size() != 2)
        {
            error = invalidImage;
            return false;
        }

        switch (type)
        {
            case RecordType::data:
                address = baseAddress + (record[1] << 8 | record[2]);
                return true;
            case RecordType::endOfFile:
                endOfFile = true;
                return false;
            case RecordType::extendedSegmentAddress:
                baseAddress = static_cast<uint32_t>(data[0] << 8 | data[1]) << 4;
                return false;
            case RecordType::extendedLinearAddress:
                baseAddress = static_cast<uint32_t>(data[0] << 8 | data[1]) << 16;
                return false;
            case RecordType::startSegmentAddress:
            case RecordType::startLinearAddress:
                return false;
            default:
                error = infra::BoundedConstString("Unsupported Intel HEX record");
                return false;
        }
    }
}
