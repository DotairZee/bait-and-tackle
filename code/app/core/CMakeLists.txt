# SPDX-License-Identifier: GPL-3.0-or-later
add_library(wh-app-core STATIC
    include/wh/app/app.hh
    include/wh/app/command_line.hh
    include/wh/app/game_files.hh
    include/wh/app/hosting_options.hh
    include/wh/app/logging.hh
    include/wh/app/settings.hh
    include/wh/app/version.hh
    src/app.cc
    src/app_sound.cc
    src/app_sound.hh
    src/command_line.cc
    src/controls/control_asked.hh
    src/controls/control_question.cc
    src/controls/control_question.hh
    src/controls/control_rows.cc
    src/controls/control_rows.hh
    src/controls/held_modifiers.hh
    src/frame_pace.cc
    src/frame_pace.hh
    src/game_files.cc
    src/logging.cc
    src/match/bot_opponent.cc
    src/match/bot_opponent.hh
    src/match/bot_teams.hh
    src/match/match_maps.cc
    src/match/match_maps.hh
    src/match/match_rounds.hh
    src/match/offline_match.cc
    src/match/offline_match.hh
    src/match/replay_maps.cc
    src/match/replay_maps.hh
    src/match/rounds_played.cc
    src/match/rounds_played.hh
    src/minimized_wake.cc
    src/minimized_wake.hh
    src/online/game_schemes.cc
    src/online/game_schemes.hh
    src/online/host_game.cc
    src/online/host_game.hh
    src/online/host_place.hh
    src/online/join_end_text.cc
    src/online/join_end_text.hh
    src/online/join_games.cc
    src/online/join_games.hh
    src/online/joined_game.cc
    src/online/joined_game.hh
    src/online/lobby_bots.cc
    src/online/lobby_bots.hh
    src/online/lobby_game.hh
    src/online/lobby_landscape.cc
    src/online/lobby_landscape.hh
    src/online/lobby_start.cc
    src/online/lobby_start.hh
    src/online/own_teams.cc
    src/online/own_teams.hh
    src/online/online_match.cc
    src/online/online_match.hh
    src/online/password_window.hh
    src/online/refusal_text.cc
    src/online/refusal_text.hh
    src/online/steam_invites.cc
    src/online/steam_invites.hh
    src/overlays/crafting_bench.cc
    src/overlays/crafting_bench.hh
    src/overlays/match_mark.cc
    src/overlays/match_mark.hh
    src/overlays/shown_page.cc
    src/overlays/shown_page.hh
    src/overlays/toast.cc
    src/overlays/toast.hh
    src/overlays/update_window.cc
    src/overlays/update_window.hh
    src/pages/add_team_page.cc
    src/pages/add_team_page.hh
    src/pages/controls_page.cc
    src/pages/controls_page.hh
    src/pages/crafting_options.cc
    src/pages/crafting_options.hh
    src/pages/crafting_page.cc
    src/pages/crafting_page.hh
    src/pages/crash_report_page.cc
    src/pages/crash_report_page.hh
    src/pages/field_text.cc
    src/pages/field_text.hh
    src/pages/hints_page.cc
    src/pages/hints_page.hh
    src/pages/host_game_page.cc
    src/pages/host_game_page.hh
    src/pages/join_game_page.cc
    src/pages/join_game_page.hh
    src/pages/lobby_page.cc
    src/pages/lobby_page.hh
    src/pages/lobby_window.hh
    src/pages/lobby_rounds.cc
    src/pages/lobby_rounds.hh
    src/pages/map_editor_page.cc
    src/pages/map_editor_page.hh
    src/pages/map_files_page.cc
    src/pages/map_files_page.hh
    src/pages/map_files_window.cc
    src/pages/map_files_window.hh
    src/pages/map_library_page.cc
    src/pages/map_library_page.hh
    src/pages/match_map_page.cc
    src/pages/match_map_page.hh
    src/pages/match_setup_page.cc
    src/pages/match_setup_page.hh
    src/pages/replays_page.cc
    src/pages/replays_page.hh
    src/pages/reset_step.hh
    src/pages/round_banner.cc
    src/pages/round_banner.hh
    src/pages/scheme_rules_page.cc
    src/pages/scheme_rules_page.hh
    src/pages/scheme_texts.cc
    src/pages/scheme_texts.hh
    src/pages/scheme_weapons_page.cc
    src/pages/scheme_weapons_page.hh
    src/pages/scheme_window.hh
    src/pages/scheme_window_page.cc
    src/pages/scheme_window_page.hh
    src/pages/sections_page.cc
    src/pages/sections_page.hh
    src/pages/settings_page.cc
    src/pages/settings_page.hh
    src/pages/update_page.cc
    src/pages/update_page.hh
    src/pages/team_editor_page.cc
    src/pages/team_editor_page.hh
    src/pages/team_steps.cc
    src/pages/sudden_death_rows.cc
    src/pages/sudden_death_rows.hh
    src/pages/team_steps.hh
    src/pages/deathmatch_page.cc
    src/pages/deathmatch_page.hh
    src/pages/lessons_page.cc
    src/pages/lessons_page.hh
    src/pages/team_texts.cc
    src/pages/team_texts.hh
    src/pages/version_line.cc
    src/pages/version_line.hh
    src/pages/vehicle_rows.cc
    src/pages/vehicle_rows.hh
    src/pages/weapon_names.cc
    src/pages/weapon_names.hh
    src/pages/welcome_page.cc
    src/pages/welcome_page.hh
    src/pages/welcome_shown.hh
    src/running_app.cc
    src/running_app.hh
    src/screens/loading_screen.cc
    src/screens/loading_screen.hh
    src/screens/match_exit.cc
    src/screens/match_exit.hh
    src/screens/match_screen.cc
    src/screens/match_screen.hh
    src/screens/match_zoom.cc
    src/screens/match_zoom.hh
    src/screens/menu_screen.cc
    src/screens/menu_screen.hh
    src/screens/menu_world.cc
    src/screens/menu_world.hh
    src/screens/porthole.cc
    src/screens/porthole.hh
    src/screens/screen.hh
    src/screens/screen_request.hh
    src/screens/stage_place.cc
    src/screens/stage_place.hh
    src/screens/stage_view.cc
    src/screens/stage_view.hh
    src/screens/wheel_notches.cc
    src/screens/wheel_notches.hh
    src/screens/world_picture.cc
    src/screens/world_picture.hh
    src/settings.cc
    src/version.cc
)
target_include_directories(wh-app-core PUBLIC include PRIVATE src)
target_compile_features(wh-app-core PUBLIC cxx_std_23)
target_link_libraries(wh-app-core
    PUBLIC wh-app-game wh-app-network wh-app-sdl wh-app-sound wh-app-updates wh-app-wormnet wh-assets wh-controls
           wh-protocol
    PRIVATE wh-app-bot wh-app-crash wh-app-menu wh-app-gpu wh-app-rmlui wh-app-steam wh-app-ui wh-app-utils wh-audio
            wh-filesystem wh-ids wh-match-setup wh-renderer wh-renderer-gpu wh-renderer-match-view wh-sim
            cxxopts::cxxopts spdlog::spdlog tomlplusplus::tomlplusplus)
wh_warnings(wh-app-core)
wh_source_groups(wh-app-core)
# build_version(), written on every build. It is added after
# wh_source_groups, whose tree holds only the source folder.
wh_build_version(wh-app-core)

# Copies the menu's fonts, with their licences, its pages, and Bait & Tackle's
# own art and sounds (art/bt.dir) next to `target`, where the app opens them
# (app.cc, menu_screen.cc and the match's resources).
function(wh_app_files target)
    set(folder ${CMAKE_CURRENT_FUNCTION_LIST_DIR})
    wh_rmlui_fonts(${target} ${folder}/fonts/Nunito-Bold.ttf ${folder}/fonts/Nunito-OFL.txt
                   ${folder}/fonts/LilitaOne-Regular.ttf ${folder}/fonts/LilitaOne-OFL.txt
                   ${folder}/fonts/JetBrainsMono-Bold.ttf ${folder}/fonts/JetBrainsMono-OFL.txt)
    wh_rmlui_pages(${target} ${folder}/pages/menu.rcss ${folder}/pages/menu-frame.rml ${folder}/pages/game.rml
                   ${folder}/pages/replays.rml ${folder}/pages/settings-general.rml
                   ${folder}/pages/settings-display.rml ${folder}/pages/settings-match.rml
                   ${folder}/pages/settings-sound.rml ${folder}/pages/settings-controls.rml ${folder}/pages/toast.rcss
                   ${folder}/pages/kind-local.png ${folder}/pages/kind-wormnet.png ${folder}/pages/kind-steam.png
                   ${folder}/pages/toast.rml ${folder}/pages/match-mark.rml ${folder}/pages/match-mark.rcss
                   ${folder}/pages/please-wait.rml ${folder}/pages/please-wait.rcss
                   ${folder}/pages/loading-spinner.rml ${folder}/pages/loading-spinner.rcss
                   ${folder}/pages/welcome.rml ${folder}/pages/match-setup.rml
                   ${folder}/pages/add-team.rml ${folder}/pages/team-editor.rml
                   ${folder}/pages/teams.rml ${folder}/pages/scheme-rules.rml ${folder}/pages/map-editor.rml
                   ${folder}/pages/map-library.rml
                   ${folder}/pages/scheme-weapons.rml ${folder}/pages/join-game.rml
                   ${folder}/pages/host-game.rml ${folder}/pages/lobby.rml ${folder}/pages/training.rml
                   ${folder}/pages/missions.rml ${folder}/pages/single-player.rml
                   ${folder}/pages/deathmatch.rml ${folder}/pages/crafting.rml ${folder}/pages/crafting.rcss
                   ${folder}/pages/update-window.rml)
    wh_rmlui_copy(${target} art ${folder}/art/bt.dir)
endfunction()

add_executable(wormhead main.cc)
target_link_libraries(wormhead PRIVATE wh-app-core wh-app-crash wh-app-game wh-app-network wh-app-sdl wh-app-steam
                                       wh-app-utils wh-app-wormnet wh-controls wh-filesystem wh-match-setup wh-protocol
                                       wh-app-updates spdlog::spdlog)
if(WIN32)
    # The mark the installer of an update waits on.
    target_link_libraries(wormhead PRIVATE wh-app-windows)
endif()
wh_warnings(wormhead)
wh_source_groups(wormhead)
# This fork plays as Bait & Tackle: the WORMHEAD name and logo are kept for
# WORMHEAD's own builds (TRADEMARK.md). The program is bait-and-tackle on
# every system, its icon is in branding/bait-and-tackle.
set_target_properties(wormhead PROPERTIES OUTPUT_NAME bait-and-tackle)
cmake_path(SET WH_APP_BRANDING NORMALIZE ${CMAKE_CURRENT_SOURCE_DIR}/../../../branding/bait-and-tackle)
# On macOS the app is a bundle, bait-and-tackle.app, with its icon and
# description (Info.plist.in); scripts/package_release.py names the bundle it
# packs "Bait & Tackle.app". The icon is made from the PNG pictures by
# macOS's iconutil, so no .icns file is kept in the repository. It is made
# before wh_app_files, which puts the fonts and pages in the bundle's
# Resources.
if(APPLE)
    set(icons ${WH_APP_BRANDING})
    set(iconset ${CMAKE_CURRENT_BINARY_DIR}/bait-and-tackle.iconset)
    set(icon_file ${CMAKE_CURRENT_BINARY_DIR}/bait-and-tackle.icns)
    # Each size of the set, and the picture of twice its size for a Retina
    # screen.
    set(icon_copies)
    set(icon_sources)
    foreach(size 16 32 128 256 512)
        math(EXPR double "${size} * 2")
        list(APPEND icon_copies
             COMMAND ${CMAKE_COMMAND} -E copy ${icons}/icon-${size}.png ${iconset}/icon_${size}x${size}.png
             COMMAND ${CMAKE_COMMAND} -E copy ${icons}/icon-${double}.png
                     ${iconset}/icon_${size}x${size}@2x.png)
        list(APPEND icon_sources ${icons}/icon-${size}.png ${icons}/icon-${double}.png)
    endforeach()
    list(REMOVE_DUPLICATES icon_sources)
    add_custom_command(OUTPUT ${icon_file}
        COMMAND ${CMAKE_COMMAND} -E rm -rf ${iconset}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${iconset}
        ${icon_copies}
        COMMAND iconutil --convert icns --output ${icon_file} ${iconset}
        DEPENDS ${icon_sources}
        COMMENT "Making the macOS icon"
        VERBATIM)
    target_sources(wormhead PRIVATE ${icon_file})
    set_source_files_properties(${icon_file} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(wormhead PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in
        MACOSX_BUNDLE_EXECUTABLE_NAME bait-and-tackle
        MACOSX_BUNDLE_ICON_FILE bait-and-tackle.icns
        MACOSX_BUNDLE_GUI_IDENTIFIER io.github.dotairzee.bait-and-tackle
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${BT_VERSION}
        MACOSX_BUNDLE_BUNDLE_VERSION ${BT_VERSION}
        MACOSX_BUNDLE_COPYRIGHT "Based on WORMHEAD. Copyright (C) 2026 the WORMHEAD authors. GPL-3.0-or-later.")
endif()
wh_app_files(wormhead)
# On Windows the executable carries the icon and the version (wormhead.rc.in). The resource
# file is made in the build folder, with the icon's full path written in. It
# is added after wh_source_groups, whose tree holds only the source folder.
if(WIN32)
    set(WH_APP_ICON ${WH_APP_BRANDING}/bait-and-tackle.ico)
    # The file's version is four numbers, the last always 0.
    string(REPLACE "." "," WH_APP_FILE_VERSION "${BT_VERSION},0")
    set(resource_file ${CMAKE_CURRENT_BINARY_DIR}/wormhead.rc)
    configure_file(wormhead.rc.in ${resource_file} @ONLY)
    target_sources(wormhead PRIVATE ${resource_file})
    set_source_files_properties(${resource_file} PROPERTIES OBJECT_DEPENDS ${WH_APP_ICON})
    source_group(Resources FILES ${resource_file})
endif()
# Setting up a match keeps about half a megabyte on the stack. Windows gives
# the main thread 1 MB and Linux 8 MB, and the tests run with 8 MB.
if(MSVC)
    target_link_options(wormhead PRIVATE /STACK:8388608)
endif()
