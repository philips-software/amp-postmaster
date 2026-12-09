#include "postmaster/programmer/TargetFlash.hpp"

namespace application
{
    namespace
    {
        constexpr uint16_t productIdStm32f76x = 0x451;
        constexpr uint16_t productIdStm32wb5x = 0x495;
    }

    hal::Flash* TargetFlash::Create(uint16_t productId, services::StBootloaderCommunicator& communicator)
    {
        switch (productId)
        {
            case productIdStm32f76x:
                return &stm32f76x.emplace(infra::MakeRange(sectorsStm32f76x), communicator);
            case productIdStm32wb5x:
                return &stm32wb5x.emplace(256, 4096, communicator);
            default:
                return nullptr;
        }
    }
}
