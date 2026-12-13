# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(wh-app-windows-tests
    monitors_tests.cc
    registry_tests.cc
    single_run_tests.cc
    sockets_tests.cc
)
target_link_libraries(wh-app-windows-tests PRIVATE wh-app-windows wh-test-support)
wh_warnings(wh-app-windows-tests)
wh_source_groups(wh-app-windows-tests)
# The timeout ends a test left waiting on a window of the system's.
catch_discover_tests(wh-app-windows-tests TEST_PREFIX "app-windows: " DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 60)
