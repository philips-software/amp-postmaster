#include "postmaster/programmer/HttpPageFus.hpp"

namespace application
{
    namespace
    {
        std::optional<FusOperation::Command> CommandFromName(infra::BoundedConstString name)
        {
            if (name == "delete")
                return FusOperation::Command::deleteWirelessStack;
            else if (name == "upgrade")
                return FusOperation::Command::upgradeWirelessStack;
            else if (name == "start")
                return FusOperation::Command::startWirelessStack;
            else
                return std::nullopt;
        }
    }

    HttpPageFus::HttpPageFus()
        : HttpPageFirmware("target/fus")
    {}

    FusOperation::Command HttpPageFus::RequestedCommand() const
    {
        return requestedCommand;
    }

    bool HttpPageFus::ServesRequest(const infra::Tokenizer& pathTokens) const
    {
        return pathTokens.Size() == 3 && pathTokens.Token(0) == "target" && pathTokens.Token(1) == "fus" && CommandFromName(pathTokens.Token(2)) != std::nullopt;
    }

    void HttpPageFus::RequestReceived(services::HttpRequestParser& parser, services::HttpServerConnection& connection)
    {
        requestedCommand = *CommandFromName(parser.PathTokens().Token(2));
        HttpPageFirmware::RequestReceived(parser, connection);
    }
}
