// SPDX-License-Identifier: GPL-3.0-or-later
// A program the app talks to in lines (wh/sdl/files/helper_program.hh),
// played by the system's own shell.
#include <wh/sdl/files/helper_program.hh>

#include <support/waiting.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <expected>
#include <string>
#include <utility>
#include <vector>

using wh::sdl::HelperProgram;

namespace {

// The system's shell, told to run `line`.
std::expected<HelperProgram, std::string> shell(const std::string& line) {
#ifdef _WIN32
    return HelperProgram::start(std::vector<std::string>{"cmd.exe", "/c", line});
#else
    return HelperProgram::start(std::vector<std::string>{"/bin/sh", "-c", line});
#endif
}

// What `program` writes until `count` lines came.
std::vector<std::string> heard(HelperProgram& program, std::size_t count) {
    std::vector<std::string> lines;
    static_cast<void>(wh::test::until([&] {
        for (std::string& line : program.heard()) {
            lines.push_back(std::move(line));
        }

        return lines.size() >= count;
    }));
    return lines;
}

}  // namespace

TEST_CASE("a helper's lines come as they are written, and its end is known", "[app]") {
    auto program = shell("echo one&& echo two");
    REQUIRE(program.has_value());
    CHECK(heard(*program, 2) == std::vector<std::string>{"one", "two"});
    CHECK(wh::test::until([&] { return !program->running(); }));
    CHECK(program->heard().empty());
}

#ifndef _WIN32
// The shell's own `read` answers a line at a time; cmd.exe has nothing as
// plain.
TEST_CASE("a helper answers what it is told, and ends as the app lets it go", "[app]") {
    auto program = shell(R"(while read -r line; do echo "heard $line"; done)");
    REQUIRE(program.has_value());
    CHECK(program->running());
    CHECK(program->say("offer me"));
    CHECK(heard(*program, 1) == std::vector<std::string>{"heard offer me"});
    CHECK(program->say("friends"));
    CHECK(heard(*program, 1) == std::vector<std::string>{"heard friends"});
}

TEST_CASE("a helper's line that never ends is kept only so far", "[app]") {
    auto program = shell("head -c 10000 /dev/zero | tr '\\0' 'a'; echo; echo end");
    REQUIRE(program.has_value());
    const std::vector<std::string> lines = heard(*program, 2);
    REQUIRE(lines.size() == 2);
    CHECK(lines.front().size() == 4096);
    CHECK(lines.back() == "end");
}
#endif

TEST_CASE("no program at all is no helper, with why", "[app]") { CHECK_FALSE(HelperProgram::start({}).has_value()); }
