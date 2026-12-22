// SPDX-License-Identifier: GPL-3.0-or-later
#include <online/lobby_landscape.hh>

#include <wh/assets/landgen/random_terrain.hh>
#include <wh/assets/maps/map.hh>
#include <wh/game/maps/landscape.hh>
#include <wh/game/maps/match_map.hh>

#include <support/captured_logs.hh>
#include <support/synthetic_game.hh>
#include <support/synthetic_match.hh>
#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <thread>

namespace {

using wh::app::LobbyLandscape;
using wh::game::Landscape;
using wh::game::LandscapeSize;
using wh::game::LandscapeType;
using wh::game::MapFile;
using wh::game::MatchCrowd;
using wh::game::MatchMapSource;

constexpr std::uint32_t FOREST = 11;
constexpr std::uint32_t ROLLING_SEED = 0xC0FFEE;
constexpr MatchCrowd TWO_TEAMS{.teams = 2, .worms = 8};
constexpr MatchCrowd FOUR_TEAMS{.teams = 4, .worms = 16};
constexpr MatchCrowd TEN_TEAMS{.teams = 10, .worms = 80};

Landscape valley(LandscapeSize size) {
    return {.header = {.seed = 42,
                       .object_seed = 43,
                       .objects_percent = 30,
                       .bridges_percent = 30,
                       .terrain_word = wh::assets::pack_terrain({.index = FOREST, .version = 0})},
            .type = LandscapeType::VALLEY,
            .size = size,
            .fitted = size == LandscapeSize::AUTO ? LandscapeSize::CLASSIC : size};
}

// A lobby which takes every map given, as HostGame does.
struct Lobby {
    Lobby() { wh::testing::install_match_files(game); }

    // A frame: whether the game took a map.
    bool frame() {
        const auto made =
            landscape.follow({.crowd = crowd, .own = own, .on_library_map = on_library_map}, game.folder().root());
        if (made) {
            own = made->file;
            rolling_seed = made->rolling_seed;
            on_library_map = false;
        }

        return made.has_value();
    }

    // Frames until the game takes a map: whether it did in 30 seconds.
    bool takes_one() {
        constexpr int MOST_WAITS = 30'000;
        for (int wait = 0; wait < MOST_WAITS; ++wait) {
            if (frame()) {
                return true;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        return false;
    }

    // Whether no map comes for a while.
    bool keeps_its_map() {
        constexpr int FRAMES = 50;
        for (int wait = 0; wait < FRAMES; ++wait) {
            if (frame()) {
                return false;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        return true;
    }

    // The game's map file is `size`'s of the valley.
    [[nodiscard]] bool on(LandscapeSize size) const {
        return own && own->thm == wh::game::landscape_thm(valley(size), game.folder().root());
    }

    wh::match_setup::test::SyntheticGame game;
    LobbyLandscape landscape;
    MatchCrowd crowd = TWO_TEAMS;
    std::optional<MapFile> own;
    std::optional<std::uint32_t> rolling_seed;
    bool on_library_map = false;
};

}  // namespace

TEST_CASE("the lobby's map of Auto's size grows and shrinks with the teams, and else stays", "[app]") {
    Lobby lobby;
    CHECK_FALSE(lobby.frame());
    lobby.landscape.choose(valley(LandscapeSize::AUTO), ROLLING_SEED);
    // One WA.exe's generator makes needs no drawing.
    REQUIRE(lobby.frame());
    CHECK(lobby.on(LandscapeSize::CLASSIC));
    CHECK(lobby.rolling_seed == ROLLING_SEED);
    CHECK(lobby.keeps_its_map());

    // A third and a fourth team come; the rolling seed stays the lobby's.
    lobby.crowd = FOUR_TEAMS;
    REQUIRE(lobby.takes_one());
    CHECK(lobby.on(LandscapeSize::LARGE));
    CHECK_FALSE(lobby.rolling_seed);
    // A worm more needs no other size.
    ++lobby.crowd.worms;
    CHECK(lobby.keeps_its_map());

    // The Map editor opens on its settings.
    Landscape expected = valley(LandscapeSize::AUTO);
    expected.fitted = LandscapeSize::LARGE;
    CHECK(lobby.landscape.source(lobby.own) == MatchMapSource(expected));

    // The teams go.
    lobby.crowd = TWO_TEAMS;
    REQUIRE(lobby.frame());
    CHECK(lobby.on(LandscapeSize::CLASSIC));
}

TEST_CASE("a team that goes while the lobby's map is drawn leaves the game on the size it needs", "[app]") {
    Lobby lobby;
    lobby.crowd = TEN_TEAMS;
    lobby.landscape.choose(valley(LandscapeSize::AUTO), std::nullopt);
    CHECK_FALSE(lobby.frame());
    lobby.crowd = FOUR_TEAMS;
    REQUIRE(lobby.takes_one());
    CHECK(lobby.on(LandscapeSize::LARGE));
    CHECK(lobby.keeps_its_map());
}

TEST_CASE("a lobby's map of a size of its own stays whoever comes, as do a map of the library and one replaced",
          "[app]") {
    Lobby lobby;
    lobby.landscape.choose(valley(LandscapeSize::SMALL), std::nullopt);
    REQUIRE(lobby.takes_one());
    CHECK(lobby.on(LandscapeSize::SMALL));
    lobby.crowd = TEN_TEAMS;
    CHECK(lobby.keeps_its_map());

    // Under a map of the library, Auto's waits.
    lobby.crowd = TWO_TEAMS;
    lobby.landscape.choose(valley(LandscapeSize::AUTO), std::nullopt);
    REQUIRE(lobby.frame());
    lobby.on_library_map = true;
    lobby.crowd = FOUR_TEAMS;
    CHECK(lobby.keeps_its_map());

    // Another file in its place ends it, and the editor opens on that.
    const MapFile another{.thm = {3, 0, 0, 0}};
    lobby.own = another;
    lobby.on_library_map = false;
    CHECK(lobby.keeps_its_map());
    CHECK(lobby.landscape.source(lobby.own) == MatchMapSource(another));
    CHECK_FALSE(lobby.landscape.source(std::nullopt));
}

TEST_CASE("a map file, and a map of a header alone, are the lobby's at once", "[app]") {
    Lobby lobby;
    const MapFile picture{.thm = {3, 0, 0, 0}};
    lobby.landscape.choose(picture, std::nullopt);
    REQUIRE(lobby.frame());
    CHECK(lobby.own == picture);

    const wh::assets::MapHeader header = valley(LandscapeSize::CLASSIC).header;
    lobby.landscape.choose(header, ROLLING_SEED);
    REQUIRE(lobby.frame());
    CHECK(lobby.own.value().thm == wh::assets::write_generated_thm(header));
    CHECK(lobby.rolling_seed == ROLLING_SEED);

    // One of the library isn't the host's own.
    lobby.landscape.choose(wh::game::LibraryMap{.name = "Bridge", .seed = 1}, std::nullopt);
    CHECK_FALSE(lobby.frame());
}

TEST_CASE("a lobby's landscape that can't be drawn leaves the game its map, and the log says why", "[app]") {
    const wh::testing::TempFolder empty("wh-app-core-landscape");
    const wh::testing::CapturedLogs logs;
    LobbyLandscape landscape;
    const std::optional<MapFile> own;
    landscape.choose(valley(LandscapeSize::LARGE), std::nullopt);
    for (int wait = 0; wait < 30'000 && logs.warnings().empty(); ++wait) {
        CHECK_FALSE(landscape.follow({.crowd = TWO_TEAMS, .own = own}, empty.root()));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    const auto warnings = logs.warnings();
    REQUIRE(warnings.size() == 1);
    CHECK(warnings.at(0).text == "the lobby keeps its map: the map's theme isn't in the game's folder");
    CHECK_FALSE(landscape.follow({.crowd = TWO_TEAMS, .own = own}, empty.root()));
}
