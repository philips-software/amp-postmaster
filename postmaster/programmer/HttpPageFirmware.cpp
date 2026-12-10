#include "postmaster/programmer/HttpPageFirmware.hpp"
#include "services/network/HttpErrors.hpp"

namespace application
{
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

    bool HttpPageFirmware::ServesRequest(const infra::Tokenizer& pathTokens) const
    {
        return pathTokens.TokenAndRest(0) == path;
    }

    void HttpPageFirmware::RequestReceived(services::HttpRequestParser& parser, services::HttpServerConnection& connection)
    {
        if (parser.Verb() != services::HttpVerb::post)
            connection.SendResponse(services::HttpResponseBadRequest::Instance());
        else
        {
            if (receptor != nullptr)
            {
                this->connection = &connection;
                remainingContent = parser.ContentLength();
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
            readerStart = this->reader->ConstructSaveMarker();
            receptor->DataReceived(access.MakeShared(*this->reader));
        }
    }

    // The page holds the last reader of a request until it responds, so the server closes the page only when the connection closes
    void HttpPageFirmware::Close()
    {
        connection = nullptr;

        if (active && !access.Referenced())
            StopReception();

        active = false;
    }

    void HttpPageFirmware::ReaderUnreferenced()
    {
        // Content keeps arriving in a reader while the receptor holds it, so count what the receptor consumed
        if (remainingContent)
            *remainingContent -= reader->ConstructSaveMarker() - readerStart;

        if (!active || remainingContent == 0)
            StopReception();
        else
            reader = nullptr;
    }

    void HttpPageFirmware::StopReception()
    {
        active = false;

        receptor->ReceptionStopped([this]()
            {
                if (connection != nullptr)
                    connection->SendResponse(services::httpResponseNoContent);

                connection = nullptr;
                reader = nullptr;
            });
    }

    HttpPageFirmware::HttpResponseNoReceptor::HttpResponseNoReceptor(infra::BoundedConstString reason)
        : services::SimpleHttpResponse("500 Internal Server Error", reason)
    {}
}
