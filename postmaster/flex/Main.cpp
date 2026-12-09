#include "args.hxx"
#include "hal/generic/FileSystemGeneric.hpp"
#include "hal/generic/SynchronousRandomDataGeneratorGeneric.hpp"
#include "hal/generic/TimerServiceGeneric.hpp"
#include "infra/timer/TimeStreaming.hpp"
#include "postmaster/flex/EchoWebSocketClientFactory.hpp"
#include "postmaster/flex/FlexFusClient.hpp"
#include "postmaster/flex/FlexHttpClient.hpp"
#include "postmaster/flex/HttpClientAuthenticationDigest.hpp"
#include "services/network/ConnectionFactoryWithNameResolver.hpp"
#include "services/network/HttpClientImpl.hpp"
#include "services/network_instantiations/NetworkAdapter.hpp"
#include "services/tracer/GlobalTracer.hpp"
#include "services/tracer/TracerOnIoOutputInfrastructure.hpp"
#include <cstdlib>

std::string Env(const char* name)
{
    auto result = std::getenv(name);
    if (result != nullptr)
        return result;
    else
        return "";
}

int main(int argc, const char* argv[], const char* env[])
{
    args::ArgumentParser parser("Firmware Lifecycle and ECHO eXchange");
    args::Group positionals(parser, "Positional arguments:");
    args::Positional<std::string> urlArgument(positionals, "url", "Postmaster url to connect to", args::Options::Required);
    args::Positional<std::string> firmwareArgument(positionals, "firmware", "Binary or Intel HEX firmware with which the target attached to Postmaster is upgraded");
    args::Group flags(parser, "Optional flags:");
    args::ValueFlag<std::string> passwordArgument(flags, "password", "Password of Postmaster", { 'p', "password" });
    args::ValueFlag<std::string> addressArgument(flags, "address", "Start address of a binary firmware, for example 0x080CE000. Intel HEX firmware contains its own addresses", { 'a', "address" });
    args::Flag fusArgument(flags, "fus", "Install the firmware as wireless stack of an STM32WB target with its firmware upgrade service: delete the installed wireless stack, upload the firmware, upgrade to it, and check that it runs", { "fus" });
    args::HelpFlag help(parser, "help", "display this help menu.", { 'h', "help" });

    try
    {
        std::string firmwareArg = Env("POSTMASTER_FIRMWARE");
        std::string urlArg = Env("POSTMASTER_IP");
        std::string passwordArg = Env("POSTMASTER_PASSWORD");
        std::string addressArg = Env("POSTMASTER_ADDRESS");
        bool fusArg = !Env("POSTMASTER_FUS").empty();

        if (firmwareArg.empty() && urlArg.empty())
        {
            parser.ParseCLI(argc, argv);
            firmwareArg = args::get(firmwareArgument);
            urlArg = args::get(urlArgument);
            passwordArg = args::get(passwordArgument);
            addressArg = args::get(addressArgument);
            fusArg = args::get(fusArgument);
        }

        static hal::TimerServiceGeneric timerService;
        static hal::SynchronousRandomDataGeneratorGeneric randomDataGenerator;
        static main_::TracerOnIoOutputInfrastructure tracer;
        static main_::NetworkAdapter network;
        static hal::FileSystemGeneric fileSystem;

        static auto firmware = !firmwareArg.empty() ? fileSystem.ReadBinaryFile(firmwareArg) : std::vector<uint8_t>{};

        // Without an address, Postmaster writes a binary firmware at the start of flash, which would overwrite the application
        if (fusArg && (firmware.empty() || (firmware.front() != ':' && addressArg.empty())))
            throw std::runtime_error("--fus requires a firmware, and --address for a binary firmware");

        static services::HttpClientConnectorWithNameResolverImpl<> connector(network.ConnectionFactoryWithNameResolver());
        static infra::BoundedString::WithStorage<512> httpUrl{ urlArg };
        static infra::BoundedString::WithStorage<512> webSocketUrl{ urlArg };
        static application::EchoWebSocketClientFactory webSocketFactory(webSocketUrl, services::PortFromUrl(webSocketUrl).value_or(80), network.ConnectionFactory(), tracer.tracer);
        static services::HttpClientWebSocketInitiation webSocketInitiation(webSocketFactory, connector,
            webSocketFactory, randomDataGenerator, services::noAutoConnect);
        static application::HttpClientAuthenticationDigest::WithMaxHeaders<10> clientAuthentication{ passwordArg, randomDataGenerator };
        static services::HttpClientAuthenticationConnector clientAuthenticationConnector{ connector, clientAuthentication };

        auto networkIdle = [&]()
        {
            return !network.NetworkActivity() && timerService.NextTrigger() == infra::TimePoint::max();
        };

        if (fusArg)
        {
            static application::FlexFusClient fusClient(httpUrl, services::PortFromUrl(httpUrl).value_or(80), clientAuthenticationConnector, firmware, addressArg, tracer.tracer);

            network.ExecuteUntil(networkIdle);
            std::cout << std::endl;
            return fusClient.Succeeded() ? 0 : 1;
        }

        static application::FlexHttpClient httpClient(httpUrl, services::PortFromUrl(httpUrl).value_or(80), clientAuthenticationConnector, firmware, addressArg, webSocketInitiation, tracer.tracer);

        network.ExecuteUntil(networkIdle);
    }
    catch (const args::Help&)
    {
        std::cout << parser;
        return 1;
    }
    catch (const std::exception& ex)
    {
        std::cout << ex.what() << std::endl;
        return 1;
    }

    return 0;
}
