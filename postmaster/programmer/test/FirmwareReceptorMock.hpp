#ifndef POSTMASTER_PROGRAMMER_FIRMWARE_RECEPTOR_MOCK_HPP
#define POSTMASTER_PROGRAMMER_FIRMWARE_RECEPTOR_MOCK_HPP

#include "postmaster/programmer/FirmwareReceptor.hpp"
#include "gmock/gmock.h"

namespace application
{
    class FirmwareReceptorMock
        : public FirmwareReceptor
    {
    public:
        MOCK_METHOD(void, ReceptionStarted, (), (override));
        MOCK_METHOD(void, DataReceived, (infra::SharedPtr<infra::StreamReaderWithRewinding> && reader), (override));
        MOCK_METHOD(void, ReceptionStopped, (const infra::Function<void()>& onDone), (override));
        MOCK_METHOD(std::optional<infra::BoundedConstString>, Error, (), (const, override));
    };
}

#endif
