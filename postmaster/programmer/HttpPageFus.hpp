#ifndef POSTMASTER_PROGRAMMER_HTTP_PAGE_FUS_HPP
#define POSTMASTER_PROGRAMMER_HTTP_PAGE_FUS_HPP

#include "postmaster/programmer/FusOperation.hpp"
#include "postmaster/programmer/HttpPageFirmware.hpp"

namespace application
{
    // Serves POST target/fus/delete, target/fus/upgrade and target/fus/start
    class HttpPageFus
        : public HttpPageFirmware
    {
    public:
        HttpPageFus();

        FusOperation::Command RequestedCommand() const;

        // Implementation of HttpPage
        bool ServesRequest(const infra::Tokenizer& pathTokens) const override;
        void RequestReceived(services::HttpRequestParser& parser, services::HttpServerConnection& connection) override;

    private:
        FusOperation::Command requestedCommand = FusOperation::Command::startWirelessStack;
    };
}

#endif
