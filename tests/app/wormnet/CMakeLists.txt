# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(wh-app-wormnet-tests
    breaking_server.hh
    game_list_tests.cc
    hosted_game_tests.cc
    hosted_lobby_tests.cc
    joined_lobby_tests.cc
    lobby_round_tests.cc
    wire_text_tests.cc
)
# The server that breaks its connections works on the system's sockets, which
# the network library keeps to its own sources.
target_include_directories(wh-app-wormnet-tests
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} $<TARGET_PROPERTY:wh-app-wormnet,SOURCE_DIR>/src
            $<TARGET_PROPERTY:wh-app-network,SOURCE_DIR>/src)
target_link_libraries(wh-app-wormnet-tests PRIVATE wh-app-wormnet wh-app-wormnet-test-support wh-test-support)
wh_warnings(wh-app-wormnet-tests)
wh_source_groups(wh-app-wormnet-tests)
# GCC 16 at -O3 reports a "potential null pointer dereference" in what
# Catch2's assertions inline of a round's choices, never null once a round
# starts: a false positive, as in tests/sim, so these tests build without that
# one warning under GCC.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(wh-app-wormnet-tests PRIVATE -Wno-null-dereference)
endif()
# The timeout keeps a connection that never ends from blocking the suite.
catch_discover_tests(wh-app-wormnet-tests TEST_PREFIX "app-wormnet: " DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 60)
