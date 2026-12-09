#include "postmaster/flex/FlexFusClient.hpp"
#include "infra/stream/InputStream.hpp"

namespace application
{
    FlexFusClient::FlexFusClient(infra::BoundedString url, uint16_t port, services::HttpClientConnector& connector, const std::vector<uint8_t>& wirelessStack, const std::string& address, services::Tracer& tracer)
        : HttpClientBasic(url, port, connector, std::chrono::minutes(10), services::noAutoConnect)
        , wirelessStack(wirelessStack)
        , address(address)
        , tracer(tracer)
    {
        tracer.Trace() << "Connecting over HTTP to " << services::HostFromUrl(url) << " port " << port;
        TraceStep();
        Connect();
    }

    bool FlexFusClient::Succeeded() const
    {
        return step == Step::done;
    }

    void FlexFusClient::Attached()
    {
        HttpClientBasic::Attached();

        status = std::nullopt;
        infra::BoundedString path = Path();

        switch (step)
        {
            case Step::deleteWirelessStack:
                path += "/target/fus/delete";
                Subject().Post(path, infra::BoundedConstString(), Headers());
                break;
            case Step::upload:
                path += "/firmware/target";
                if (!address.empty())
                {
                    path += "?address=";
                    path += address;
                }
                Subject().Post(path, infra::ByteRangeAsString(infra::MakeRange(wirelessStack)), Headers());
                break;
            case Step::upgrade:
                path += "/target/fus/upgrade";
                Subject().Post(path, infra::BoundedConstString(), Headers());
                break;
            default:
                path += "/target/fus/start";
                Subject().Post(path, infra::BoundedConstString(), Headers());
                break;
        }
    }

    void FlexFusClient::StatusAvailable(services::HttpStatusCode statusCode)
    {
        HttpClientBasic::StatusAvailable(statusCode);

        status = statusCode;
        if (statusCode != services::HttpStatusCode::NoContent)
            tracer.Trace() << "Failed with status " << statusCode;
    }

    void FlexFusClient::HeaderAvailable(services::HttpHeader header)
    {}

    void FlexFusClient::BodyAvailable(infra::SharedPtr<infra::StreamReader>&& reader)
    {
        infra::DataInputStream::WithErrorPolicy stream(*reader, infra::noFail);

        while (!stream.Empty())
            tracer.Trace() << infra::ByteRangeAsString(stream.ContiguousRange());
    }

    void FlexFusClient::Done()
    {
        if (status != services::HttpStatusCode::NoContent)
            return;

        step = static_cast<Step>(static_cast<int>(step) + 1);
        TraceStep();

        if (step != Step::done)
            Connect();
    }

    void FlexFusClient::Error(bool intermittentFailure)
    {
        tracer.Trace() << "Connection to Postmaster failed";
    }

    void FlexFusClient::TraceStep()
    {
        switch (step)
        {
            case Step::deleteWirelessStack:
                tracer.Trace() << "Deleting the wireless stack";
                break;
            case Step::upload:
                tracer.Trace() << "Uploading the wireless stack";
                break;
            case Step::upgrade:
                tracer.Trace() << "Upgrading to the wireless stack";
                break;
            case Step::start:
                tracer.Trace() << "Checking that the wireless stack runs";
                break;
            default:
                tracer.Trace() << "Wireless stack installed";
                break;
        }
    }
}
