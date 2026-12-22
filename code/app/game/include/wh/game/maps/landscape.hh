// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/assets/landgen/landscape.hh>
#include <wh/assets/maps/map.hh>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wh::game {

// The Map editor's types of land: assets::LandscapeShape's, in its order, and
// one of them picked by the map's seed.
enum class LandscapeType : std::uint8_t {
    SINGLE_ISLAND,
    TWO_ISLANDS,
    LOW_ISLAND,
    VALLEY,
    CAVE,
    TUNNELS,
    FUNNEL,
    OPEN_CAVERN,
    MANY_ISLANDS,
    SKY_ISLANDS,
    FORTS,
    TOWERS,
    FLAT,
    RANDOM,
};

inline constexpr std::int32_t LANDSCAPE_TYPES = assets::LANDSCAPE_SHAPES + 1;

enum class LandscapeSize : std::uint8_t {
    // The size that fits the teams playing.
    AUTO,
    SMALL,
    // WA.exe's own, 1920 x 696.
    CLASSIC,
    LARGE,
    // "Huge" on the pages; HUGE is a macro of the Windows headers.
    VERY_LARGE,
    GIANT,
    WIDE,
    TALL,
};

inline constexpr std::int32_t LANDSCAPE_SIZES = 8;

// The teams a match has, and their worms together.
struct MatchCrowd {
    std::size_t teams = 0;
    std::size_t worms = 0;

    friend bool operator==(const MatchCrowd&, const MatchCrowd&) = default;
};

// The size Auto gives a match on a land of this shape: the smallest of
// Classic, Large, Huge and Giant whose ground, the length its worms can stand
// on, gives each worm and each team its share, and which has a place for
// every worm and for the match's mines and barrels. Past what Giant has,
// Giant. Any number of teams and worms will do: 10 teams of 8 worms have
// their places on a Giant map of every shape.
[[nodiscard]] LandscapeSize fitting_size(assets::LandscapeShape shape, MatchCrowd crowd);

struct LandscapeExtent {
    std::uint16_t width = 0;
    std::uint16_t height = 0;
    // The places for worms and mines the match finds at least, putting
    // girders in where the land has fewer. A land WA.exe's own generator
    // makes has assets::DEFAULT_SPAWN_QUOTA, as WA.exe's do.
    std::uint16_t worm_places = 0;
};

// The extent of a size but AUTO, which has none of its own and reads as
// CLASSIC.
[[nodiscard]] LandscapeExtent landscape_extent(LandscapeSize size);

// A land the Map editor's generator makes: its settings and its seeds, which
// always make the same land.
struct Landscape {
    // The seeds, objects, bridges, theme and border. The outline and the
    // cavern flag are the type's (landscape_header).
    assets::MapHeader header;
    LandscapeType type = LandscapeType::RANDOM;
    LandscapeSize size = LandscapeSize::AUTO;
    // The size it has now: `size`, or for AUTO the one that fits the teams.
    // Never AUTO.
    LandscapeSize fitted = LandscapeSize::CLASSIC;

    friend bool operator==(const Landscape&, const Landscape&) = default;
};

// A new land of `header`'s seeds, theme, objects and bridges, of the type
// its outline is, its size Auto's for `crowd`.
[[nodiscard]] Landscape new_landscape(const assets::MapHeader& header, MatchCrowd crowd);

// The type of a header's outline.
[[nodiscard]] LandscapeType header_type(const assets::MapHeader& header);

// `landscape` with its size right for `crowd`. Whether that changed it: only
// Auto follows the teams.
bool fit_landscape(Landscape& landscape, MatchCrowd crowd);

// The land's shape: its type's, or the one a RANDOM land's seed picks,
// whatever its size.
[[nodiscard]] assets::LandscapeShape landscape_shape(const Landscape& landscape);

// Whether WA.exe's own generator makes the land: one of its eight outlines at
// its one size, whose map file is a header and no picture.
[[nodiscard]] bool original_landscape(const Landscape& landscape);

// The land's header: its shape's outline and cavern flag, and the places for
// worms its size has.
[[nodiscard]] assets::MapHeader landscape_header(const Landscape& landscape);

// The land as data\current.thm: its header alone when WA.exe's generator
// makes it, else the picture of it, drawn with the theme in `game_folder`.
// Why not.
[[nodiscard]] std::expected<std::vector<std::uint8_t>, std::string> landscape_thm(
    const Landscape& landscape, const std::filesystem::path& game_folder);

// The land's seeds as the editor shows them and reads them back: the seed,
// and after a colon the object seed, but for a map whose object seed is the
// seed's own next one (assets::roll_seed).
[[nodiscard]] std::string seed_text(const assets::MapHeader& header);

struct LandscapeSeeds {
    std::uint32_t seed = 0;
    std::uint32_t object_seed = 0;

    friend bool operator==(const LandscapeSeeds&, const LandscapeSeeds&) = default;
};

// The seeds typed, spaces round them ignored; none for text that is no seed.
[[nodiscard]] std::optional<LandscapeSeeds> read_seed_text(std::string_view text);

}  // namespace wh::game
