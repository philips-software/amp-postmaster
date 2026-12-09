#ifndef POSTMASTER_PROGRAMMER_INTEL_HEX_PARSER_HPP
#define POSTMASTER_PROGRAMMER_INTEL_HEX_PARSER_HPP

#include "infra/util/BoundedString.hpp"
#include "infra/util/BoundedVector.hpp"
#include "infra/util/ByteRange.hpp"
#include <cstdint>
#include <optional>

namespace application
{
    // Parses an Intel HEX image one character at a time
    class IntelHexParser
    {
    public:
        // Returns true when c completes a data record. Address() and Data() describe that record until the next call to Feed.
        bool Feed(char c);

        std::optional<infra::BoundedConstString> Error() const;
        bool EndOfFile() const;
        uint32_t Address() const;
        infra::ConstByteRange Data() const;

    private:
        bool AddCharacter(char c);
        bool ProcessRecord();

    private:
        infra::BoundedVector<uint8_t>::WithMaxSize<5 + 255> record;
        bool inRecord = false;
        std::optional<uint8_t> highNibble;
        uint32_t baseAddress = 0;
        uint32_t address = 0;
        bool endOfFile = false;
        std::optional<infra::BoundedConstString> error;
    };
}

#endif
