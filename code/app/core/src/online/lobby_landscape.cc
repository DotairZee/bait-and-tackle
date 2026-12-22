// SPDX-License-Identifier: GPL-3.0-or-later
#include <online/lobby_landscape.hh>

#include <wh/assets/maps/map.hh>
#include <wh/game/maps/landscape.hh>
#include <wh/game/maps/match_map.hh>

#include <spdlog/spdlog.h>

#include <cstdint>
#include <exception>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <variant>

namespace wh::app {

void LobbyLandscape::choose(const game::MatchMapSource& map, std::optional<std::uint32_t> rolling_seed) {
    ready_.reset();
    landscape_.reset();
    file_.reset();
    changed_ = false;
    rolling_seed_ = rolling_seed;
    if (const auto* landscape = std::get_if<game::Landscape>(&map)) {
        landscape_ = *landscape;
        changed_ = true;
    } else if (const auto* file = std::get_if<game::MapFile>(&map)) {
        ready_ = Made{.file = *file, .rolling_seed = rolling_seed};
    } else if (const auto header = game::map_header(map)) {
        ready_ = Made{.file = {.thm = assets::write_generated_thm(*header)}, .rolling_seed = rolling_seed};
    }
}

std::optional<LobbyLandscape::Made> LobbyLandscape::made(const Thm& thm) {
    changed_ = false;
    if (!thm) {
        spdlog::warn("the lobby keeps its map: {}", thm.error());
        landscape_.reset();
        return std::nullopt;
    }

    file_ = game::MapFile{.thm = *thm};
    return Made{.file = *file_, .rolling_seed = std::exchange(rolling_seed_, std::nullopt)};
}

std::optional<LobbyLandscape::Made> LobbyLandscape::follow(const Lobby& lobby,
                                                           const std::filesystem::path& game_folder) {
    if (ready_) {
        return std::exchange(ready_, std::nullopt);
    }

    std::optional<Thm> drawn;
    if (drawing_ && drawing_->thm.done()) {
        Drawing done = std::move(*drawing_);
        drawing_.reset();
        // One chosen, or sized again, since is drawn next.
        if (landscape_ == done.landscape) {
            drawn = done.thm.take();
        }
    }

    if (landscape_ && file_ && lobby.own != file_) {
        landscape_.reset();
    }

    if (!landscape_) {
        return std::nullopt;
    }

    // A map of the library over it stays the game's, whoever comes.
    const bool followed = !file_ || !lobby.on_library_map;
    if (followed && game::fit_landscape(*landscape_, lobby.crowd)) {
        changed_ = true;
        drawn.reset();
    }

    if (drawn) {
        return made(*drawn);
    }

    if (!changed_ || drawing_) {
        return std::nullopt;
    }

    if (game::original_landscape(*landscape_)) {
        return made(game::landscape_thm(*landscape_, game_folder));
    }

    try {
        drawing_.emplace(*landscape_, utils::Background<Thm>([landscape = *landscape_, game_folder]() -> Thm {
            try {
                return game::landscape_thm(landscape, game_folder);
            } catch (const std::exception& error) {
                return std::unexpected(std::string(error.what()));
            }
        }));
    } catch (const std::system_error& error) {
        // Without a thread for it, the map isn't drawn.
        return made(std::unexpected(std::string(error.what())));
    }

    return std::nullopt;
}

std::optional<game::MatchMapSource> LobbyLandscape::source(const std::optional<game::MapFile>& own) const {
    if (!own) {
        return std::nullopt;
    }

    return landscape_ && file_ == own ? game::MatchMapSource(*landscape_) : game::MatchMapSource(*own);
}

}  // namespace wh::app
