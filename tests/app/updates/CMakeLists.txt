# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(wh-app-updates-tests
    install_tests.cc
    manifest_tests.cc
    sha256_tests.cc
    updater_tests.cc
)
target_link_libraries(wh-app-updates-tests PRIVATE wh-app-updates wh-app-utils wh-test-support)
wh_warnings(wh-app-updates-tests)
wh_source_groups(wh-app-updates-tests)
# The timeout ends a test left waiting on a program it started.
catch_discover_tests(wh-app-updates-tests TEST_PREFIX "app-updates: " DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 60)
