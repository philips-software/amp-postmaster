#ifndef POSTMASTER_PROGRAMMER_BOOTLOADER_CONNECTOR_HPP
#define POSTMASTER_PROGRAMMER_BOOTLOADER_CONNECTOR_HPP

#include "infra/util/BoundedString.hpp"
#include "infra/util/Function.hpp"
#include "services/st_util/StBootloaderCommunicator.hpp"

namespace application
{
    class BootloaderConnector
    {
    protected:
        BootloaderConnector() = default;
        BootloaderConnector(const BootloaderConnector& other) = delete;
        BootloaderConnector& operator=(const BootloaderConnector& other) = delete;
        ~BootloaderConnector() = default;

    public:
        // Synchronizes with the target's bootloader through a new communicator. onError reports a failed synchronization,
        // and later the errors of commands through Communicator().
        virtual void Connect(const infra::Function<void()>& onConnected, const infra::Function<void(infra::BoundedConstString reason)>& onError) = 0;
        virtual services::StBootloaderCommunicator& Communicator() = 0;

        // Resets the target, after which it starts its bootloader again
        virtual void RestartTarget(const infra::Function<void()>& onRestarted) = 0;
    };
}

#endif
