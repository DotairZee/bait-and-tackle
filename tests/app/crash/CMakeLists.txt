# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(wh-app-crash-tests
    crash_report_tests.cc
    crash_watch_tests.cc
)
target_link_libraries(wh-app-crash-tests PRIVATE wh-app-crash wh-test-support wh-zlib)
# The issue forms, one of which the report's link fills in.
target_compile_definitions(wh-app-crash-tests PRIVATE WH_ISSUE_FORMS_DIR="${PROJECT_SOURCE_DIR}/.github/ISSUE_TEMPLATE")
wh_warnings(wh-app-crash-tests)
wh_source_groups(wh-app-crash-tests)
catch_discover_tests(wh-app-crash-tests TEST_PREFIX "app-crash: " DISCOVERY_MODE PRE_TEST)
