// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/sdl/files/programs.hh>

#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>

#include <SDL3/SDL_stdinc.h>

#include <filesystem>
#include <string>
#include <vector>

namespace {

// The system's shell, told to run `line`.
std::vector<std::string> shell(const std::string& line) {
#ifdef _WIN32
    return {"cmd.exe", "/c", line};
#else
    return {"/bin/sh", "-c", line};
#endif
}

}  // namespace

TEST_CASE("a program run is waited for, and what it returned is given back", "[app]") {
    CHECK(wh::sdl::run_program(shell("exit 3")) == 3);
    CHECK(wh::sdl::run_program(shell("exit 0")) == 0);
}

TEST_CASE("a program that isn't there, or none at all, runs nothing and says why", "[app]") {
    const auto missing = wh::sdl::run_program(std::vector<std::string>{"no-such-program-anywhere-at-all"});
    // SDL reports a program it can't start either way: as an error, or, on
    // a system that starts it in a child first, as the child's failure.
    CHECK((!missing.has_value() || missing.value() != 0));
    CHECK_FALSE(wh::sdl::run_program({}).has_value());
    CHECK_FALSE(wh::sdl::start_program({}).has_value());
}

TEST_CASE("a program started runs on its own", "[app]") {
    const wh::testing::TempFolder temp("wh-programs");
    const std::filesystem::path made = temp.root() / "made";
#ifdef _WIN32
    // Without quotes: SDL escapes those inside an argument, which cmd.exe
    // doesn't read. A temporary folder's path has no spaces on CI.
    const std::string line = "type nul > " + made.string();
#else
    const std::string line = "touch '" + made.string() + "'";
#endif
    REQUIRE(wh::sdl::start_program(shell(line)).has_value());
    // It ends by itself; a run of the shell waits for it to have.
    for (int tries = 0; tries < 200 && !std::filesystem::exists(made); ++tries) {
        REQUIRE(wh::sdl::run_program(shell("exit 0")).has_value());
    }
    CHECK(std::filesystem::exists(made));
}

TEST_CASE("an environment variable's text is read, and one not set is none", "[app]") {
    // Windows keeps a variable's name as it was set, PATH as Path, and SDL
    // looks a name up exactly: the test sets its own.
    REQUIRE(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "BAIT_AND_TACKLE_TEST", "set", true));
    CHECK(wh::sdl::environment_text("BAIT_AND_TACKLE_TEST") == "set");
    CHECK_FALSE(wh::sdl::environment_text("BAIT_AND_TACKLE_NOT_SET_ANYWHERE").has_value());
}
