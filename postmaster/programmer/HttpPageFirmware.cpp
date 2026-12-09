#include "postmaster/programmer/HttpPageFirmware.hpp"
#include "services/network/HttpErrors.hpp"
#include <limits>

namespace application
{
    namespace
    {
        // Decimal, or hexadecimal with a 0x prefix
        std::optional<uint32_t> ParseNumber(infra::BoundedConstString text)
        {
            uint32_t base = 10;
            if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
            {
                base = 16;
                text = text.substr(2);
            }

            if (text.empty())
                return std::nullopt;

            uint64_t value = 0;
            for (auto c : text)
            {
                uint32_t digit = 0;
                if (c >= '0' && c <= '9')
                    digit = c - '0';
                else if (base == 16 && c >= 'a' && c <= 'f')
                    digit = c - 'a' + 10;
                else if (base == 16 && c >= 'A' && c <= 'F')
                    digit = c - 'A' + 10;
                else
                    return std::nullopt;

                value = value * base + digit;
                if (value > std::numeric_limits<uint32_t>::max())
                    return std::nullopt;
            }

            return static_cast<uint32_t>(value);
        }
    }

    HttpPageFirmware::HttpPageFirmware(infra::BoundedConstString path)
        : path(path)
    {}

    void HttpPageFirmware::SetReceptor(FirmwareReceptor& newReceptor)
    {
        receptor = &newReceptor;
    }

    void HttpPageFirmware::ResetReceptor(infra::BoundedConstString reason)
    {
        // ResetReceptor may only be called when the network has gone down and the connections have already been destructed.
        // When all connections have been cleaned up, then this object is not active anymore
        really_assert(!active);

        infra::ReConstruct(response, reason);
        receptor = nullptr;
    }

    std::optional<uint32_t> HttpPageFirmware::Address() const
    {
        return address;
    }

    bool HttpPageFirmware::ServesRequest(const infra::Tokenizer& pathTokens) const
    {
        return pathTokens.TokenAndRest(0) == path;
    }

    // Besides address, the query may contain the password p of AuthenticatedHttpPage
    bool HttpPageFirmware::ParseQuery(infra::BoundedConstString query)
    {
        address = std::nullopt;

        infra::Tokenizer parameters(query, '&');
        for (std::size_t i = 0; i != parameters.Size(); ++i)
        {
            infra::Tokenizer keyAndValue(parameters.Token(i), '=');
            auto key = keyAndValue.Token(0);

            if (key == "address")
            {
                address = ParseNumber(keyAndValue.TokenAndRest(1));
                if (!address)
                    return false;
            }
            else if (key != "p")
                return false;
        }

        return true;
    }

    void HttpPageFirmware::RequestReceived(services::HttpRequestParser& parser, services::HttpServerConnection& connection)
    {
        if (parser.Verb() != services::HttpVerb::post || !ParseQuery(parser.Query()))
            connection.SendResponse(services::HttpResponseBadRequest::Instance());
        else
        {
            if (receptor != nullptr)
            {
                this->connection = &connection;
                receptor->ReceptionStarted();
                active = true;
            }
            else
                connection.SendResponse(response);
        }
    }

    void HttpPageFirmware::DataReceived(infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader)
    {
        if (receptor != nullptr)
        {
            this->reader = std::move(reader);
            receptor->DataReceived(access.MakeShared(*this->reader));
        }
    }

    void HttpPageFirmware::Close()
    {
        active = false;

        if (receptor != nullptr && !access.Referenced())
        {
            receptor->ReceptionStopped([this]()
                {
                    ReceptionDone();
                });
        }
        else
            connection = nullptr;
    }

    void HttpPageFirmware::ReaderUnreferenced()
    {
        if (!active)
        {
            receptor->ReceptionStopped([this]()
                {
                    ReceptionDone();
                });
        }

        reader = nullptr;
    }

    void HttpPageFirmware::ReceptionDone()
    {
        if (connection != nullptr)
        {
            auto error = receptor->Error();
            if (error)
            {
                infra::ReConstruct(errorResponse, *error);
                connection->SendResponse(errorResponse);
            }
            else
                connection->SendResponse(services::httpResponseNoContent);
        }

        connection = nullptr;
    }

    HttpPageFirmware::HttpResponseError::HttpResponseError(infra::BoundedConstString reason)
        : services::SimpleHttpResponse("500 Internal Server Error", reason)
    {}
}
