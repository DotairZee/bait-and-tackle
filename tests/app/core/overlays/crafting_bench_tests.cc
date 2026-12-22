// SPDX-License-Identifier: GPL-3.0-or-later
#include <overlays/crafting_bench.hh>
#include <pages/crafting_page.hh>

#include <wh/assets/game_files/team.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/profile/default_bindings.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/game/match/frame_clock.hh>
#include <wh/game/match/match.hh>
#include <wh/game/match/match_teams.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/ids/weapon.hh>
#include <wh/rmlui/page_layer.hh>
#include <wh/rmlui/ui.hh>
#include <wh/sdl/files/folders.hh>
#include <wh/sdl/gpu/gpu.hh>
#include <wh/sdl/window/video.hh>
#include <wh/sdl/window/window.hh>
#include <wh/sim/crafting/craft_order.hh>
#include <wh/sim/state/crafting.hh>
#include <wh/ui/input.hh>

#include <support/builtin_schemes_folder.hh>
#include <support/builtin_schemes_program.hh>
#include <support/captured_logs.hh>
#include <support/installed_schemes.hh>
#include <support/shown_words.hh>
#include <support/synthetic_game.hh>
#include <support/synthetic_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <utility>

using wh::app::CraftingBench;
using wh::game::FrameClock;
using wh::game::Match;
using wh::ids::Weapon;
using wh::rmlui::PageLayer;
using wh::rmlui::UI;
using wh::rmlui::test::shown_words;
using wh::sim::PartSupply;
using wh::ui::ActionChanged;
using wh::ui::Key;
using wh::ui::KeyChanged;
using wh::ui::UIAction;

namespace {

constexpr int WIDTH = 1280;
constexpr int HEIGHT = 720;
// The first turn is on, its worm not yet moving.
constexpr std::uint64_t TURN_STARTED_MS = 3500;

template <typename T>
T must(std::expected<T, std::string>&& result) {
    if (!result) {
        FAIL(result.error());
    }

    return std::move(result).value();
}

// An interface on a hidden window, with the page's fonts and model.
struct BenchUI {
    BenchUI()
        : window(must(wh::sdl::create_window("wh-app-core-tests", WIDTH, HEIGHT, wh::sdl::WindowState::NORMAL,
                                             wh::sdl::WindowMode::WINDOWED)))
        , device(must(wh::sdl::create_gpu_device()))
        , swapchain(must(wh::sdl::create_swapchain(device, window)))
        , ui(must(UI::create(device, swapchain))) {
        const std::filesystem::path fonts = must(wh::sdl::base_folder()) / "fonts";
        for (const auto& file : std::filesystem::directory_iterator(fonts)) {
            if (file.path().extension() == ".ttf") {
                must(ui.load_font(file.path()));
            }
        }

        must(CraftingBench::add_model(ui));
    }

    wh::sdl::Video video;
    wh::sdl::Window window;
    wh::sdl::GpuDevice device;
    wh::sdl::Swapchain swapchain;
    UI ui;
};

// A match of two teams Match setup chose, with crafting on, in its first turn.
struct BenchMatch {
    explicit BenchMatch(PartSupply parts) : match(started(game, parts)) {
        REQUIRE(match.show(WIDTH, HEIGHT, {}));
        play(TURN_STARTED_MS);
    }

    void play(std::uint64_t for_ms) {
        for (const std::uint64_t until = now + for_ms; now < until; now += FrameClock::FRAME_MS) {
            match.advance(now, devices);
        }
    }

    // The weapon panel's cell or key for the bench pressed.
    void ask() { match.input()->panel().ask_bench(); }

    static Match started(const wh::match_setup::test::SyntheticGame& game, PartSupply parts) {
        constexpr std::uint32_t SEED = 1234;
        wh::testing::install_match_files(game);
        wh::game::LocalChoices choices{.scheme = wh::game::MatchScheme(wh::assets::test::made_builtin_schemes()),
                                       .teams = {},
                                       .map = wh::game::seeded_map(SEED),
                                       .rolling_seed = SEED,
                                       .bt = {.on = true, .crafting = {.on = true, .starting_parts = parts}}};
        for (std::int8_t team = 0; team < 2; ++team) {
            wh::assets::Team saved;
            saved.name = wh::assets::make_team_name(std::format("Team {}", team));
            REQUIRE(choices.teams.add(saved, team));
        }

        return Match::start(choices, game.folder().root(), wh::testing::folder_builtin_schemes(game.folder().root()),
                            wh::controls::default_bindings())
            .value();
    }

    wh::match_setup::test::SyntheticGame game;
    Match match;
    wh::controls::Devices devices;
    std::uint64_t now = 0;
};

std::filesystem::path page_file() { return must(wh::sdl::base_folder()) / "pages" / "crafting.rml"; }

}  // namespace

TEST_CASE("the crafting page opens over the match once its panel asks, and closes on its keys and with the match",
          "[app][crafting]") {
    if (!wh::sdl::gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    const wh::testing::CapturedLogs logs;
    BenchUI shown;
    BenchMatch played(PartSupply::SOME);
    CraftingBench bench(page_file());
    bench.follow(shown.ui, &played.match);
    CHECK_FALSE(bench.shown());
    CHECK_FALSE(bench.apply_input(KeyChanged{.key = Key::ESCAPE, .down = true}, shown.ui));
    CHECK_FALSE(bench.apply_action(wh::app::CLOSE_BENCH_ACTION, played.match, shown.ui));

    const auto open = [&] {
        played.ask();
        bench.follow(shown.ui, &played.match);
        REQUIRE(bench.shown());
        CHECK(shown.ui.shows(PageLayer::MENU));
    };
    open();
    CHECK(wh::app::bench_tile_kind(shown.ui.focused("crafting")).has_value());
    CHECK(shown_words(shown.ui, "crafting", "craft-status") == "The bench makes or dismantles one thing a turn.");
    // Another key goes on to the page.
    CHECK_FALSE(bench.apply_input(KeyChanged{.key = Key::DOWN, .down = true}, shown.ui));
    CHECK_FALSE(bench.apply_input(KeyChanged{.key = Key::C, .down = true, .repeat = true}, shown.ui));
    CHECK(bench.apply_input(KeyChanged{.key = Key::ESCAPE, .down = true}, shown.ui));
    CHECK_FALSE(bench.shown());
    CHECK_FALSE(shown.ui.shows(PageLayer::MENU));

    open();
    CHECK(bench.apply_input(KeyChanged{.key = Key::C, .down = true}, shown.ui));
    open();
    CHECK(bench.apply_input(ActionChanged{.action = UIAction::BACK, .down = true}, shown.ui));
    open();
    CHECK(bench.apply_action(wh::app::CLOSE_BENCH_ACTION, played.match, shown.ui));
    CHECK_FALSE(bench.shown());
    open();
    bench.follow(shown.ui, nullptr);
    CHECK_FALSE(bench.shown());
    // The made-up game has none of the weapons' pictures, and nothing else is
    // wrong with the page.
    for (const wh::testing::Logged& warning : logs.warnings()) {
        CHECK(warning.text.starts_with("the crafting page has no picture "));
    }
}

TEST_CASE("a tile pressed goes on to the card's button, whose press the bench takes once a turn", "[app][crafting]") {
    if (!wh::sdl::gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    BenchUI shown;
    BenchMatch played(PartSupply::LOTS);
    CraftingBench bench(page_file());
    played.ask();
    bench.follow(shown.ui, &played.match);
    REQUIRE(bench.shown());
    const auto own = [&]() -> const wh::sim::CraftingBench& { return *wh::sim::bench_of(played.match.state(), 1); };
    const auto press = [&](std::string_view action) {
        CHECK(bench.apply_action(action, played.match, shown.ui));
        bench.follow(shown.ui, &played.match);
        shown.ui.refresh();
    };

    press(wh::app::bench_tile_id(Weapon::BAZOOKA_PIE));
    CHECK(shown.ui.focused("crafting") == wh::app::CRAFT_ID);
    CHECK(own().making == Weapon::NONE);
    press(wh::app::CRAFT_ID);
    CHECK(shown.ui.focused("crafting") == wh::app::bench_tile_id(Weapon::BAZOOKA_PIE));
    // On its way to the match, and a second press gives no second order.
    press(wh::app::CRAFT_ID);
    CHECK(shown_words(shown.ui, "crafting", "craft-status") == "The bench is free again when your next turn starts.");
    played.play(FrameClock::FRAME_MS * 4);
    bench.follow(shown.ui, &played.match);
    shown.ui.refresh();
    CHECK(own().making == Weapon::BAZOOKA_PIE);
    CHECK(own().next_order == 1);
    CHECK(shown_words(shown.ui, "crafting", "craft-status") ==
          "Making: Bazooka Pie. You have it when your next turn starts.");

    // Used, it makes nothing more, and a tile keeps the light.
    press(wh::app::CRAFT_ID);
    CHECK(own().next_order == 1);
    CHECK_FALSE(bench.apply_action("game:play", played.match, shown.ui));
}

TEST_CASE("a page that does not load leaves the match as it was", "[app][crafting]") {
    if (!wh::sdl::gpu_available()) {
        SKIP("no video driver or GPU device");
    }

    BenchUI shown;
    BenchMatch played(PartSupply::SOME);
    CraftingBench bench("no/such/page.rml");
    const wh::testing::CapturedLogs logs;
    played.ask();
    bench.follow(shown.ui, &played.match);
    CHECK_FALSE(bench.shown());
    CHECK_FALSE(logs.logged().empty());
}
