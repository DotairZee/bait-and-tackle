// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/game/maps/landscape.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/utils/background.hh>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace wh::app {

// The host's own map as the lobby sends it: a map file, made from what the
// New random map row or the Map editor gave. A landscape's file is drawn on a
// thread of its own, since drawing it takes frames, and while the map is the
// game's one whose size is Auto's is drawn again as the teams that come and
// go need another size.
class LobbyLandscape {
public:
    // A map for the game to take.
    struct Made {
        game::MapFile file;
        // The rolling seed the map leaves; none to keep the lobby's.
        std::optional<std::uint32_t> rolling_seed;

        friend bool operator==(const Made&, const Made&) = default;
    };

    // The lobby this frame: its teams, the last map file the host made
    // (HostGame::own_map), and whether the game is on a map of the library.
    struct Lobby {
        game::MatchCrowd crowd;
        const std::optional<game::MapFile>& own;
        bool on_library_map = false;
    };

    // The host chose this map, which follow() gives once its file is made.
    void choose(const game::MatchMapSource& map, std::optional<std::uint32_t> rolling_seed);

    // Once a frame while the app holds the lobby. The map the game takes now:
    // the one chosen, or the same landscape at the size the teams need now.
    // A map file of the host's that isn't this one's ends its landscape.
    [[nodiscard]] std::optional<Made> follow(const Lobby& lobby, const std::filesystem::path& game_folder);

    // The host's own map as the Map editor opens on it: the landscape `own`
    // was made from, or `own` itself.
    [[nodiscard]] std::optional<game::MatchMapSource> source(const std::optional<game::MapFile>& own) const;

private:
    using Thm = std::expected<std::vector<std::uint8_t>, std::string>;

    struct Drawing {
        game::Landscape landscape;
        utils::Background<Thm> thm;
    };

    // The landscape's file, `thm`, is the map; why it isn't is the log's.
    [[nodiscard]] std::optional<Made> made(const Thm& thm);

    // A map chosen that needs no drawing.
    std::optional<Made> ready_;
    std::optional<game::Landscape> landscape_;
    std::optional<std::uint32_t> rolling_seed_;
    // The file last made from the landscape; none until one was.
    std::optional<game::MapFile> file_;
    // Its settings changed since.
    bool changed_ = false;
    std::optional<Drawing> drawing_;
};

}  // namespace wh::app
