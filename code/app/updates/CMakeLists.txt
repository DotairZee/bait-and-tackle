# SPDX-License-Identifier: GPL-3.0-or-later
# Bait & Tackle's updater: what a release offers (manifest), the SHA-256 that
# checks a download, which kind of copy this is and how a new version takes
# its place (install), and the checks and downloads themselves (updater).
# It fetches with the system's curl and starts programs through wh-app-sdl,
# and on Windows starts the installer through wh-app-windows.
add_library(wh-app-updates STATIC
    include/wh/updates/install.hh
    include/wh/updates/manifest.hh
    include/wh/updates/sha256.hh
    include/wh/updates/updater.hh
    src/install.cc
    src/manifest.cc
    src/sha256.cc
    src/updater.cc
)
target_include_directories(wh-app-updates PUBLIC include)
target_compile_features(wh-app-updates PUBLIC cxx_std_23)
target_link_libraries(wh-app-updates PRIVATE wh-app-sdl wh-app-utils spdlog::spdlog)
if(WIN32)
    target_link_libraries(wh-app-updates PRIVATE wh-app-windows)
endif()
wh_warnings(wh-app-updates)
wh_source_groups(wh-app-updates)
