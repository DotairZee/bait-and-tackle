// SPDX-License-Identifier: GPL-3.0-or-later
// The Game page's key hints, read from its page file: they stay the same
// wherever the focus is, so nothing on the page flickers as it moves.
#include <wh/sdl/files/folders.hh>

#include <catch2/catch_test_macros.hpp>

#include <expected>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

TEST_CASE("the Game page's PLAY shows no key, and its footer always says the key chooses", "[app]") {
    const std::expected<std::filesystem::path, std::string> folder = wh::sdl::base_folder();
    REQUIRE(folder.has_value());
    std::ifstream file(folder.value() / "pages" / "game.rml");
    REQUIRE(file);
    std::string play;
    std::vector<std::string> hints;
    for (std::string line; std::getline(file, line);) {
        if (line.contains(R"(id="play-face")")) {
            play = line;
        }
        if (line.starts_with(R"(<div class="hint)")) {
            hints.push_back(line);
        }
    }

    CHECK(play.contains("PLAY"));
    CHECK_FALSE(play.contains("glyph"));
    REQUIRE(hints.size() == 1);
    CHECK(hints.front() == R"(<div class="hint"><div class="glyph round pad-only">A</div>)"
                           R"(<div class="glyph key-only">Enter</div><div>Choose</div></div>)");
}
