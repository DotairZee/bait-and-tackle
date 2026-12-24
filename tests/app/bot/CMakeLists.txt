# SPDX-License-Identifier: GPL-3.0-or-later
# wh-app-bot's tests: one file per module, on the test game folder's offline
# match (support/synthetic_match.hh), played on rehearsals alone.
add_executable(wh-app-bot-tests
    alliance_tests.cc
    arsenal_tests.cc
    bot_match.hh
    choice_tests.cc
    crate_drop.hh
    crafting_tests.cc
    hands_tests.cc
    item_plans_tests.cc
    judge_tests.cc
    lull_tests.cc
    match_facts_tests.cc
    misses_tests.cc
    plan_tests.cc
    player_tests.cc
    position_tests.cc
    reach_tests.cc
    rope_search_tests.cc
    rules_tests.cc
    turn_record_tests.cc
    vehicle_plans_tests.cc
    walkers_tests.cc
    way_field_tests.cc
)
# The sim's own headers: a test sets a crate down as the match does.
target_include_directories(wh-app-bot-tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    $<TARGET_PROPERTY:wh-sim,SOURCE_DIR>/src
)
target_link_libraries(wh-app-bot-tests PRIVATE wh-app-bot wh-match-setup wh-test-support)
wh_warnings(wh-app-bot-tests)
wh_source_groups(wh-app-bot-tests)
# GCC 16 at -O3 reports a "potential null pointer dereference" in what
# Catch2's assertions inline of a turn's record, never null in a rehearsal
# given one: a false positive, as in tests/sim, so these tests build without
# that one warning under GCC.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(wh-app-bot-tests PRIVATE -Wno-null-dereference)
endif()
catch_discover_tests(wh-app-bot-tests TEST_PREFIX "app-bot: " DISCOVERY_MODE PRE_TEST)
