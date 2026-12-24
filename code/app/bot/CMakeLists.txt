# SPDX-License-Identifier: GPL-3.0-or-later
# The bot: a player that plays a match through the keys, the buttons and the
# pointer alone, choosing each turn by playing its tries on copies of the
# match. Plain C++ over the engine (wh-controls, wh-ids, wh-match-engine,
# wh-sim) and wh-app-utils: neither SDL nor the app's match, so a tool and the app both use it.
add_library(wh-app-bot STATIC
    include/wh/bot/arsenal.hh
    include/wh/bot/choice.hh
    include/wh/bot/crafting.hh
    include/wh/bot/hands.hh
    include/wh/bot/item_plans.hh
    include/wh/bot/judge.hh
    include/wh/bot/lull.hh
    include/wh/bot/match_facts.hh
    include/wh/bot/misses.hh
    include/wh/bot/plan.hh
    include/wh/bot/player.hh
    include/wh/bot/position.hh
    include/wh/bot/reach.hh
    include/wh/bot/rehearsal.hh
    include/wh/bot/rope_search.hh
    include/wh/bot/rules.hh
    include/wh/bot/turn_record.hh
    include/wh/bot/vehicle_plans.hh
    include/wh/bot/walkers.hh
    include/wh/bot/way_field.hh
    src/arsenal.cc
    src/choice.cc
    src/crafting.cc
    src/hands.cc
    src/in_parallel.hh
    src/item_plans.cc
    src/judge.cc
    src/lull.cc
    src/match_facts.cc
    src/misses.cc
    src/plan.cc
    src/player.cc
    src/position.cc
    src/reach.cc
    src/rehearsal.cc
    src/rope_search.cc
    src/rules.cc
    src/turn_record.cc
    src/vehicle_plans.cc
    src/walkers.cc
    src/way_field.cc
)
target_include_directories(wh-app-bot PUBLIC include)
target_compile_features(wh-app-bot PUBLIC cxx_std_23)
target_link_libraries(wh-app-bot PUBLIC wh-controls wh-ids wh-match-engine wh-math wh-sim PRIVATE wh-app-utils)
wh_warnings(wh-app-bot)
wh_source_groups(wh-app-bot)
