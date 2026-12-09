add_executable(postmaster.frontend.test)
emil_build_for(postmaster.frontend.test BOOL EMIL_BUILD_TESTS)
emil_add_test(postmaster.frontend.test)

target_link_libraries(postmaster.frontend.test PUBLIC
    gmock_main
    postmaster.frontend
    infra.timer_test_helper
    infra.util_test_helper
    services.network_test_doubles
)

target_sources(postmaster.frontend.test PRIVATE
    TestReportingHttpServer.cpp
)
