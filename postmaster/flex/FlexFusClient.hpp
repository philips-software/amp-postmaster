#ifndef POSTMASTER_FLEX_FUS_CLIENT_HPP
#define POSTMASTER_FLEX_FUS_CLIENT_HPP

#include "services/network/HttpClientBasic.hpp"
#include "services/tracer/Tracer.hpp"
#include <optional>
#include <string>
#include <vector>

namespace application
{
    // Installs a wireless stack on the STM32WB target of a Postmaster with the target's firmware upgrade service (FUS):
    // deletes the installed wireless stack, uploads the new one, upgrades to it, and checks that it runs
    class FlexFusClient
        : private services::HttpClientBasic
    {
    public:
        FlexFusClient(infra::BoundedString url, uint16_t port, services::HttpClientConnector& connector, const std::vector<uint8_t>& wirelessStack, const std::string& address, services::Tracer& tracer);

        bool Succeeded() const;

    protected:
        // Implementation of HttpClientBasic
        void Attached() override;
        void StatusAvailable(services::HttpStatusCode statusCode) override;
        void HeaderAvailable(services::HttpHeader header) override;
        void BodyAvailable(infra::SharedPtr<infra::StreamReader>&& reader) override;
        void Done() override;
        void Error(bool intermittentFailure) override;

    private:
        enum class Step
        {
            deleteWirelessStack,
            upload,
            upgrade,
            start,
            done
        };

        void TraceStep();

    private:
        const std::vector<uint8_t>& wirelessStack;
        std::string address;
        services::Tracer& tracer;

        Step step = Step::deleteWirelessStack;
        std::optional<services::HttpStatusCode> status;
    };
}

#endif
