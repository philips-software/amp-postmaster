add_executable(postmaster.programmer.test)
emil_build_for(postmaster.programmer.test BOOL EMIL_BUILD_TESTS)
emil_add_test(postmaster.programmer.test)

target_link_libraries(postmaster.programmer.test PUBLIC
    gmock_main
    postmaster.programmer
    hal.interfaces_test_doubles
    infra.timer_test_helper
    infra.util_test_helper
    services.network_test_doubles
    services.st_util_doubles
)

target_sources(postmaster.programmer.test PRIVATE
    FirmwareReceptorMock.hpp
    StreamReaderClaimingData.hpp
    TestFirmwareReceptorResetTarget.cpp
    TestFirmwareReceptorToTargetFlash.cpp
    TestFlashImageWriter.cpp
    TestFusOperation.cpp
    TestHttpPageFirmware.cpp
    TestHttpPageFus.cpp
    TestIntelHexParser.cpp
    TestTargetFlash.cpp
)
