# SPDX-License-Identifier: GPL-3.0-or-later
# WORMHEAD's version, read when the project is configured: WH_VERSION,
# MAJOR.MINOR.PATCH, from the greatest release tag (cmake/ReadVersion.cmake).
# -DWH_VERSION=1.2.3 sets it instead, for a build made without the tags, and
# stays in the build folder until -DWH_VERSION= clears it.
# Nothing in the repository writes the number down: a release is its tag
# (docs/building.md, "Versions").
#
# Bait & Tackle, this fork, has a version of its own, BT_VERSION, read from
# BAIT_AND_TACKLE_VERSION at the repository's root: it is what the app names,
# and what its updater compares (code/app/core/src/updates). Each release
# raises it in that file.
#
# wh_build_version(target) adds build_version.cc to `target`: build_version()
# (wh/app/version.hh), with BT_VERSION, WH_VERSION and the commit the build is
# made from.
# The commit is read on every build, not at configure time, so a build after
# a new commit names that one. Without git, or outside a git checkout, the
# version has no commit.
include_guard(GLOBAL)

find_package(Git QUIET)
include(${CMAKE_CURRENT_LIST_DIR}/ReadVersion.cmake)

set(WH_VERSION "" CACHE STRING "WORMHEAD's version, MAJOR.MINOR.PATCH; empty reads it from the greatest release tag")
if(WH_VERSION STREQUAL "")
    wh_read_version(${CMAKE_CURRENT_LIST_DIR}/.. "${GIT_EXECUTABLE}" WH_VERSION)
    # A new tag configures the project again, so the build names it: git
    # writes each new tag as a file in refs/tags, which changes the folder.
    # packed-refs is left out: git rewrites it whenever a branch is deleted.
    if(GIT_EXECUTABLE)
        execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse --path-format=absolute --git-path refs/tags
                        WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}/..
                        RESULT_VARIABLE failed
                        OUTPUT_VARIABLE tags_folder
                        OUTPUT_STRIP_TRAILING_WHITESPACE
                        ERROR_QUIET)
        if(NOT failed AND IS_DIRECTORY ${tags_folder})
            set_property(DIRECTORY ${CMAKE_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${tags_folder})
        endif()
    endif()
elseif(NOT WH_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "WH_VERSION is \"${WH_VERSION}\", not MAJOR.MINOR.PATCH")
endif()
set(bt_version_file ${CMAKE_CURRENT_LIST_DIR}/../BAIT_AND_TACKLE_VERSION)
file(STRINGS ${bt_version_file} BT_VERSION LIMIT_COUNT 1)
if(NOT BT_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR "BAIT_AND_TACKLE_VERSION holds \"${BT_VERSION}\", not MAJOR.MINOR.PATCH")
endif()
set_property(DIRECTORY ${CMAKE_SOURCE_DIR} APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${bt_version_file})
message(STATUS "Bait & Tackle ${BT_VERSION}, based on WORMHEAD ${WH_VERSION}")

function(wh_build_version target)
    set(output ${CMAKE_CURRENT_BINARY_DIR}/build_version.cc)
    set(template ${CMAKE_CURRENT_SOURCE_DIR}/src/build_version.cc.in)
    add_custom_target(${target}-version
        COMMAND ${CMAKE_COMMAND} -DVERSION=${BT_VERSION} -DBASED_ON=${WH_VERSION} -DGIT=${GIT_EXECUTABLE}
                -DSOURCE_DIR=${CMAKE_CURRENT_FUNCTION_LIST_DIR}/.. -DTEMPLATE=${template} -DOUTPUT=${output}
                -P ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/WriteVersion.cmake
        BYPRODUCTS ${output}
        DEPENDS ${template} ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/WriteVersion.cmake
        COMMENT "Reading the commit for build_version.cc"
        VERBATIM)
    target_sources(${target} PRIVATE ${output})
    add_dependencies(${target} ${target}-version)
    source_group(Generated FILES ${output})
endfunction()
