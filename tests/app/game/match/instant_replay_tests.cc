// SPDX-License-Identifier: GPL-3.0-or-later
// The instant replay of a match played here, on its frames: the turn that ends
// the round shown again, on the land as it was when the turn started.
#include <world_ops.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/assets/landgen/land_builder.hh>
#include <wh/assets/pictures/rgb.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/events/key.hh>
#include <wh/controls/events/key_event.hh>
#include <wh/controls/profile/default_bindings.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/game/match/frame_clock.hh>
#include <wh/game/match/match.hh>
#include <wh/game/match/match_look.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/game/world/draw_backend.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/renderer/gpu/frame_ops.hh>
#include <wh/renderer/palette/palette.hh>
#include <wh/renderer/raster/indexed_surface.hh>
#include <wh/sim/state/match_state.hh>

#include <support/builtin_schemes_program.hh>
#include <support/installed_schemes.hh>
#include <support/level_archive_builder.hh>
#include <support/op_raster.hh>
#include <support/synthetic_game.hh>
#include <support/synthetic_match.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <variant>

using wh::controls::Key;
using wh::game::DrawBackend;
using wh::game::FrameClock;
using wh::game::Match;
using wh::match_setup::QuickOption;
using wh::match_setup::StepEnds;
using wh::match_setup::StepWay;

namespace {

// A screen that holds the whole of a generated map, so the camera stays put.
constexpr std::int32_t WIDTH = 1920;
constexpr std::int32_t HEIGHT = 1080;
// The screen is back from black by then.
constexpr int FADED_IN = 100;

// Two teams of one weak worm each, on a seed's map.
wh::game::LocalChoices one_blast_ends_it() {
    constexpr std::uint32_t MAP_SEED = 1234;
    constexpr int MOST_STEPS = 10;

    wh::game::LocalChoices chosen{.scheme = wh::game::MatchScheme(wh::assets::test::made_builtin_schemes()),
                                  .teams = {},
                                  .map = wh::game::seeded_map(MAP_SEED),
                                  .rolling_seed = wh::testing::ROLLING_SEED};
    for (std::int8_t team = 0; team < 2; ++team) {
        wh::assets::Team saved;
        saved.name = wh::assets::make_team_name(std::format("Team {}", team));
        REQUIRE(chosen.teams.add(saved, team));
        while (chosen.teams.teams()[static_cast<std::size_t>(team)].worm_count > 1) {
            chosen.teams.step_worms(static_cast<std::size_t>(team), StepWay::DOWN);
        }
    }

    for (int step = 0; step < MOST_STEPS; ++step) {
        chosen.scheme.step_quick_option(QuickOption::WORM_ENERGY, StepWay::DOWN, StepEnds::STOP);
    }

    return chosen;
}

// The match played here on `backend`, shown on the whole map.
struct Played {
    explicit Played(DrawBackend backend) : match(started(game)) {
        match.set_backend(backend);
        REQUIRE(match.show(WIDTH, HEIGHT, {}));
        play(FADED_IN);
        draw();
        palette = shown;
    }

    static Match started(const wh::match_setup::test::SyntheticGame& game) {
        wh::testing::install_match_files(game, wh::testing::Sky::PAINTED, wh::testing::WindArrows::DRAWN,
                                         wh::testing::QUICK_SPRITES);
        return Match::start(one_blast_ends_it(), game.folder().root(),
                            wh::testing::folder_builtin_schemes(game.folder().root()), wh::controls::default_bindings())
            .value();
    }

    // The match as it is now, drawn.
    void draw() {
        const wh::game::MatchFrame drawn = match.frame();
        shown = drawn.palette;
        if (const auto* ops = std::get_if<wh::renderer::gpu::FrameOps>(&drawn.drawn)) {
            raster.run(*ops, surface);
        } else {
            const auto& pixels = wh::game::testing::pixels_of(drawn.drawn);
            for (std::int32_t y = 0; y < HEIGHT; ++y) {
                for (std::int32_t x = 0; x < WIDTH; ++x) {
                    surface.row(x, y, 1)[0] = pixels.at(x, y);
                }
            }
        }
    }

    // A frame of the app's time, not drawn.
    void advance() {
        match.advance(now, devices);
        now += FrameClock::FRAME_MS;
    }

    void play(int frames) {
        for (int played = 0; played < frames; ++played) {
            advance();
        }
    }

    void press(Key key) {
        devices.apply(wh::controls::KeyEvent{.key = key, .down = true});
        play(2);
        devices.apply(wh::controls::KeyEvent{.key = key, .down = false});
        play(2);
    }

    [[nodiscard]] bool replaying() const { return match.state().transient.sync.replaying != 0; }

    // Played until `done`, a minute at most.
    template <typename Done>
    void play_until(Done done) {
        constexpr int MOST_FRAMES = 3000;
        for (int played = 0; played < MOST_FRAMES && !done(); ++played) {
            advance();
        }

        REQUIRE(done());
    }

    [[nodiscard]] bool cratered() const { return match.state().terrain_undo.used != 0; }

    // The pixels of the land the screen shows, by the colours its art gives
    // them: a change of the land shows from the second frame drawn.
    [[nodiscard]] std::ptrdiff_t land() {
        draw();
        draw();
        return std::ranges::count_if(surface.pixels(), [this](std::uint8_t pixel) {
            const wh::assets::Rgb colour = palette.at(pixel);
            return colour == wh::assets::test::SOIL_COLOUR || colour == wh::assets::test::TEXTURE_COLOUR ||
                   colour == wh::assets::test::GRASS_COLOUR;
        });
    }

    wh::match_setup::test::SyntheticGame game;
    Match match;
    wh::controls::Devices devices;
    std::uint64_t now = 0;
    wh::renderer::gpu::testing::OpRaster raster;
    wh::renderer::IndexedSurface surface{WIDTH, HEIGHT};
    wh::renderer::Palette palette{};
    wh::renderer::Palette shown{};
};

}  // namespace

TEST_CASE("the replay of the turn that ends the round shows the land as the turn found it, and its crater after",
          "[game]") {
    const DrawBackend backend = GENERATE(DrawBackend::SDL, DrawBackend::CPU);
    // Dynamite's key, on a worm whose turn has started, well before its fuse
    // is out.
    constexpr Key DYNAMITE = Key::F5;
    constexpr int TURN_STARTED = 300;
    // Pixels: the crater under the worm is far more.
    constexpr std::ptrdiff_t A_CRATER = 1000;

    Played played(backend);
    played.play(TURN_STARTED);
    const std::ptrdiff_t whole = played.land();
    played.press(DYNAMITE);
    played.press(Key::SPACE);
    CHECK(played.land() == whole);
    played.play_until([&] { return played.cratered(); });
    const std::ptrdiff_t cratered = played.land();
    CHECK(cratered < whole - A_CRATER);

    // The round is over, and its last turn is shown again: the land is put
    // back while the screen is still black.
    played.play_until([&] { return played.replaying(); });
    CHECK(played.land() == whole);

    // The dynamite goes off again, and the land stays cratered once the replay
    // is over.
    played.play_until([&] { return played.cratered(); });
    CHECK(played.replaying());
    CHECK(played.land() == cratered);
    played.play_until([&] { return !played.replaying(); });
    CHECK(played.land() == cratered);
}
