// SPDX-License-Identifier: GPL-3.0-or-later
// A game folder the tests write for themselves and an offline match of
// two teams set up from it, so what a match is drawn with is tested without
// the installed game: the few pictures the set-up reads, one small font for
// all the HUD's, the wind bar's arrows, the water's fill, a generated map's
// theme with a sky, unless the test leaves the arrows or the sky out, and
// every sprite the match registers as one frame of one pixel, which gives
// the sim its animations' timing.
#pragma once

#include <wh/assets/game_files/scheme.hh>
#include <wh/assets/game_files/team.hh>
#include <wh/assets/landgen/land_builder.hh>
#include <wh/assets/maps/map.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/assets/sprites/sprite_table.hh>
#include <wh/assets/text/hud_fonts.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/match_setup/match_setup.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/setup/built_match.hh>

#include <support/builtin_schemes_program.hh>
#include <support/font_record.hh>
#include <support/level_archive_builder.hh>
#include <support/synthetic_game.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wh::testing {

inline constexpr assets::Rgb SKY_COLOUR{.red = 60, .green = 90, .blue = 200};

enum class Sky : std::uint8_t {
    PAINTED,
    MISSING
};

enum class WindArrows : std::uint8_t {
    DRAWN,
    MISSING
};

// The wind bar's arrow strips are as tall as the bar's inside, and longer
// than half of it by the arrows' scroll.
inline constexpr std::uint16_t WIND_ARROWS_WIDTH = 104;
inline constexpr std::uint16_t WIND_ARROWS_HEIGHT = 13;

// How fast the made-up sprites play: so slowly that a match's animations
// never end, or each over in a few steps. A worm knocked over gets up only at
// its animation's end, so a turn that hurts one goes on to its end only with
// the quick ones.
inline constexpr std::uint32_t ENDLESS_SPRITES = 1;
inline constexpr std::uint32_t QUICK_SPRITES = 0x2000;

// A font with every printable ASCII character, each 4 by 6 in a cell of 8.
inline std::vector<std::uint8_t> small_font() {
    std::vector<renderer::testing::GlyphRecord> glyphs;
    for (std::uint8_t character = ' '; character <= '~'; ++character) {
        glyphs.push_back({.character = character, .top = 1, .width = 4, .height = 6});
    }

    return renderer::testing::font_record(8, glyphs);
}

// A one-frame sprite for each of the table's the records don't have yet.
inline void add_sprites(std::vector<match_setup::test::ArchiveRecord>& records,
                        std::span<const assets::SpriteTableEntry> table, std::uint32_t rate = ENDLESS_SPRITES) {
    for (const assets::SpriteTableEntry& entry : table) {
        const std::string name(entry.file);
        if (std::ranges::none_of(records, [&name](const auto& record) { return record.name == name; })) {
            records.push_back({name, match_setup::test::one_frame_sprite(rate)});
        }
    }
}

inline void install_match_files(const match_setup::test::SyntheticGame& game, Sky sky = Sky::PAINTED,
                                WindArrows arrows = WindArrows::DRAWN, std::uint32_t sprite_rate = ENDLESS_SPRITES) {
    constexpr std::uint32_t GENERATED_THEMES = 29;
    const auto solid = [](std::uint16_t, std::uint16_t) { return true; };

    std::vector<match_setup::test::ArchiveRecord> gfx = match_setup::test::gfx_records();
    for (const assets::HudFontFile& font : assets::hud_font_files()) {
        gfx.push_back({std::string(font.file), small_font()});
    }

    if (arrows == WindArrows::DRAWN) {
        for (const char* strip : {"windl.img", "windr.img"}) {
            gfx.push_back({strip, match_setup::test::gfx_picture(WIND_ARROWS_WIDTH, WIND_ARROWS_HEIGHT, solid)});
        }
    }

    add_sprites(gfx, assets::gfx_sprites(), sprite_rate);
    add_sprites(gfx, assets::bungee_sprites(), sprite_rate);
    game.archive("DATA\\Gfx\\Gfx.dir", gfx);
    // What a shown match draws from: the same records and the UI's colours.
    gfx.push_back({"colours.img", match_setup::test::gfx_picture(9, 1, solid)});
    game.archive("DATA\\Gfx\\Gfx0.dir", gfx);
    std::vector<match_setup::test::ArchiveRecord> water{{"fill.img", match_setup::test::gfx_picture(1, 1, solid)}};
    add_sprites(water, assets::water_sprites(), sprite_rate);
    game.archive("DATA\\Gfx\\Water.dir", water);
    // Every generated theme's archive, so the seeded map finds whichever it
    // rolls.
    std::vector<match_setup::test::ArchiveRecord> theme = assets::test::terrain_records();
    if (sky == Sky::PAINTED) {
        theme.push_back(
            {"gradient.img", assets::test::palette_picture(
                                 8, 2, {SKY_COLOUR}, [](std::uint16_t, std::uint16_t) { return std::uint8_t{1}; })});
    }

    for (std::uint32_t terrain = 0; terrain < GENERATED_THEMES; ++terrain) {
        game.archive(assets::land_level_archive_path(assets::ThmType::GENERATED, terrain).value(), theme);
    }
}

// The map library's map `name`, and its theme's archive: a 640 x 400
// picture, earth below row 300.
inline void install_library_map(const match_setup::test::SyntheticGame& game, std::string_view name) {
    constexpr std::uint16_t WIDTH = 640;
    constexpr std::uint16_t HEIGHT = 400;
    constexpr std::uint16_t EARTH_FROM = 300;
    game.archive(assets::named_map_theme_directory() + "\\Level.dir", assets::test::level_records());
    game.write(assets::named_map_path(name),
               assets::test::img_file(WIDTH, HEIGHT, {{110, 70, 30}, {1, 2, 3}}, [](std::uint16_t, std::uint16_t y) {
                   return static_cast<std::uint8_t>(y >= EARTH_FROM);
               }));
}

// The rolling seed of the match the tests set up. Odd, it gives the second
// alliance the first turn.
inline constexpr std::uint32_t ROLLING_SEED = 0xDEADBEEF;

// A team's worms in the match the tests set up, unless a test asks for more.
inline constexpr std::int8_t WORMS_PER_TEAM = 2;

// The side of each team, two against each other unless a test asks for more.
inline const std::vector<std::int8_t> TWO_SIDES{0, 1};

// Teams of `worms` worms each on a generated map, one for each of `sides`.
inline match_setup::LiveRequest offline_request(std::uint32_t rolling_seed = ROLLING_SEED,
                                                std::int8_t worms = WORMS_PER_TEAM,
                                                std::span<const std::int8_t> sides = TWO_SIDES) {
    match_setup::LiveChoices choices;
    const assets::SchemeBody intermediate = wh::assets::test::made_builtin_schemes().load(2);
    std::ranges::copy(intermediate.bytes, choices.scheme.begin());
    choices.builtin_scheme = 2;

    for (const std::int8_t alliance : sides) {
        const auto index = static_cast<std::int8_t>(choices.teams.size());
        assets::Team team;
        team.name = assets::make_team_name(std::format("Team {}", index));
        for (std::size_t worm = 0; worm < team.worm_names.size(); ++worm) {
            team.worm_names.at(worm) = assets::make_team_name(std::format("Worm {}", worm));
        }

        choices.teams.push_back({.team = team,
                                 .store_index = index,
                                 .alliance = alliance,
                                 .worm_count = worms,
                                 .handicap = 0,
                                 .player = std::nullopt});
    }

    choices.map_thm = {2, 0, 0, 0};
    assets::MapHeader header;
    header.seed = 1234;
    header.object_seed = 5678;
    header.terrain_word = 3;
    const auto bytes = assets::write_map_header(header);
    choices.map_thm.insert(choices.map_thm.end(), bytes.begin(), bytes.end());
    choices.rolling_seed = rolling_seed;
    return match_setup::live_request(choices, wh::assets::test::made_builtin_schemes()).value();
}

struct SyntheticMatchOptions {
    Sky sky = Sky::PAINTED;
    std::uint32_t rolling_seed = ROLLING_SEED;
    std::int8_t worms_per_team = WORMS_PER_TEAM;
    // The side of each team; teams with the same one are allied.
    std::vector<std::int8_t> sides = TWO_SIDES;
    // Keep the setup's checkpoints (SyntheticMatch::trace).
    bool traced = false;
    // A Bait & Tackle match, with its own weapons besides WA's.
    sim::setup::BtChoice bt{};
    // How fast the sprites play: ENDLESS_SPRITES or QUICK_SPRITES.
    std::uint32_t sprite_rate = ENDLESS_SPRITES;
};

// The game folder with the match set up from it.
struct SyntheticMatch {
    explicit SyntheticMatch(const SyntheticMatchOptions& options = {}) {
        install_match_files(game, options.sky, WindArrows::DRAWN, options.sprite_rate);
        match_setup::LiveRequest offline = offline_request(options.rolling_seed, options.worms_per_team, options.sides);
        offline.request.bt = options.bt;
        auto set_up = match_setup::set_up_match(offline.request, offline.land, folder(), match_setup::GfxArchive::GFX,
                                                options.traced ? &trace : nullptr);
        REQUIRE(set_up);
        land_dat = std::move(set_up->land_dat);
        built = std::move(set_up->built);
        start_checksum = set_up->start_checksum;
    }

    [[nodiscard]] filesystem::GameFolder folder() const { return game.folder(); }

    match_setup::test::SyntheticGame game;
    // With SyntheticMatchOptions::traced, the setup's checkpoints on the way
    // to the match: S3 (`finalized`) is the match as the construction of its
    // objects takes it.
    match_setup::SetupTrace trace;
    std::vector<std::uint8_t> land_dat;
    std::unique_ptr<sim::setup::BuiltMatch> built;
    std::uint32_t start_checksum = 0;
};

// The match the tests set up, at S3: as the construction of its objects
// takes it, with no object yet.
inline sim::setup::BuiltMatch synthetic_before_tree(const SyntheticMatchOptions& options) {
    SyntheticMatchOptions traced = options;
    traced.traced = true;
    const SyntheticMatch match(traced);
    REQUIRE(match.trace.finalized != nullptr);
    return *match.trace.finalized;
}

}  // namespace wh::testing
