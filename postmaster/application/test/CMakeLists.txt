add_executable(postmaster.application.test)
emil_build_for(postmaster.application.test BOOL EMIL_BUILD_TESTS)
emil_add_test(postmaster.application.test)

target_link_libraries(postmaster.application.test PUBLIC
    gmock_main
    postmaster.application
    hal.interfaces_test_doubles
    infra.event_test_helper
    services.network_test_doubles
)

target_sources(postmaster.application.test PRIVATE
    TestTraceForwarder.cpp
)
