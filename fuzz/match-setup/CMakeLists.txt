# SPDX-License-Identifier: GPL-3.0-or-later
# wh-match-setup's libFuzzer targets.
foreach(target bt_rules land_facts wide_teams)
    add_executable(wh-match-setup-${target}-fuzz ${target}_fuzz.cc)
    wh_warnings(wh-match-setup-${target}-fuzz)
    wh_source_groups(wh-match-setup-${target}-fuzz)
    target_link_libraries(wh-match-setup-${target}-fuzz PRIVATE wh-match-setup)
    target_link_options(wh-match-setup-${target}-fuzz PRIVATE ${WH_FUZZER_LINK_OPTIONS})
endforeach()
