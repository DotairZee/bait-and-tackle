# SPDX-License-Identifier: GPL-3.0-or-later
# Command-line checks over the libraries: replays played through them.

# Plays replays through wh-sim and checks them against their own checksums,
# or recordings of WA.exe's state against wh-sim's; and plays a replay's
# sound through wh-audio.
add_executable(wh-sim-replay sim_replay.cc)
target_link_libraries(wh-sim-replay PRIVATE wh-assets wh-audio wh-filesystem wh-match-engine wh-match-setup wh-protocol
                                            wh-renderer wh-renderer-match-view wh-sim)
wh_warnings(wh-sim-replay)
wh_source_groups(wh-sim-replay)

# Plays replays through wh-controls: the keys that make each step's commands.
add_executable(wh-input-replay input_replay.cc)
target_link_libraries(wh-input-replay PRIVATE wh-controls wh-filesystem wh-match-engine wh-match-setup wh-protocol
                                              wh-sim)
wh_warnings(wh-input-replay)
wh_source_groups(wh-input-replay)

# Both read WA_GAME_DIR with std::getenv, which MSVC's runtime (under cl and
# clang-cl) marks deprecated as unsafe; the warnings would make that an error.
if(MSVC)
    target_compile_definitions(wh-sim-replay PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(wh-input-replay PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# The bot (wh-app-bot) plays a local match on the app's match (wh-app-game)
# with keys alone, each item drilled or the whole arsenal, and the round is
# saved as WA saves it: only with the app.
if(TARGET wh-app-game)
    add_executable(wh-bot-proof bot_proof.cc bot_tastes.hh bot_turn_use.hh)
    target_link_libraries(wh-bot-proof
        PRIVATE wh-app-bot wh-app-game wh-assets wh-controls wh-filesystem wh-ids wh-match-engine wh-match-setup
                wh-protocol wh-sim)
    wh_warnings(wh-bot-proof)
    wh_source_groups(wh-bot-proof)

    # The bot thinks each turn of players' replays through from the match as
    # it stands, beside what the player did.
    add_executable(wh-bot-turns bot_turns.cc bot_tastes.hh bot_turn_use.hh)
    target_link_libraries(wh-bot-turns PRIVATE wh-app-bot wh-controls wh-filesystem wh-match-engine wh-match-setup
                                               wh-protocol wh-sim)
    wh_warnings(wh-bot-turns)
    wh_source_groups(wh-bot-turns)
endif()
