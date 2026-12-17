# SPDX-License-Identifier: GPL-3.0-or-later
# Crash and hang reports, and the zip a player sends of them: the C
# library's signals on Linux and macOS, wh-app-windows' handlers on Windows.
# Depends on wh-app-utils and zlib (wh-zlib); wh-app-windows on Windows.
add_library(wh-app-crash STATIC
    include/wh/crash/crash_report.hh
    include/wh/crash/crash_watch.hh
    src/crash_report.cc
    src/zip_writer.cc
    src/zip_writer.hh
)
if(WIN32)
    target_sources(wh-app-crash PRIVATE src/windows_crash_watch.cc)
else()
    target_sources(wh-app-crash PRIVATE src/posix_crash_watch.cc)
endif()
target_include_directories(wh-app-crash PUBLIC include PRIVATE src)
target_compile_features(wh-app-crash PUBLIC cxx_std_23)
target_link_libraries(wh-app-crash PRIVATE wh-app-utils wh-zlib)
if(WIN32)
    target_link_libraries(wh-app-crash PRIVATE wh-app-windows)
else()
    target_link_libraries(wh-app-crash PRIVATE ${CMAKE_DL_LIBS})
endif()
wh_warnings(wh-app-crash)
wh_source_groups(wh-app-crash)
