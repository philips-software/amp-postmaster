#ifndef POSTMASTER_PROGRAMMER_HTTP_PAGE_FIRMWARE_HPP
#define POSTMASTER_PROGRAMMER_HTTP_PAGE_FIRMWARE_HPP

#include "postmaster/programmer/FirmwareReceptor.hpp"
#include "services/network/HttpServer.hpp"
#include <cstdint>
#include <optional>

namespace application
{
    class HttpPageFirmware
        : public services::HttpPage
    {
    public:
        HttpPageFirmware(infra::BoundedConstString path);

        void SetReceptor(FirmwareReceptor& newReceptor);
        void ResetReceptor(infra::BoundedConstString reason);

        // The address query parameter of the current request, such as ?address=0x08008000
        std::optional<uint32_t> Address() const;

        // Implementation of HttpPage
        virtual bool ServesRequest(const infra::Tokenizer& pathTokens) const override;
        virtual void RequestReceived(services::HttpRequestParser& parser, services::HttpServerConnection& connection) override;
        virtual void DataReceived(infra::SharedPtr<infra::StreamReaderWithRewinding>&& reader) override;
        virtual void Close() override;

    private:
        bool ParseQuery(infra::BoundedConstString query);
        void ReaderUnreferenced();
        void ReceptionDone();

    private:
        class HttpResponseError
            : public services::SimpleHttpResponse
        {
        public:
            HttpResponseError(infra::BoundedConstString reason);
        };

    private:
        infra::BoundedConstString path;
        FirmwareReceptor* receptor = nullptr;
        HttpResponseError response{ "Receptor not set" };
        HttpResponseError errorResponse{ "" };

        services::HttpServerConnection* connection = nullptr;
        bool active = false;
        std::optional<uint32_t> address;

        infra::SharedPtr<infra::StreamReaderWithRewinding> reader;
        infra::AccessedBySharedPtr access{ [this]()
            {
                ReaderUnreferenced();
            } };
    };
}

#endif
