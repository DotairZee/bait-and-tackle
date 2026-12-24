// SPDX-License-Identifier: GPL-3.0-or-later
#include <resources/match_resources.hh>
#include <resources/panel_picture.hh>

#include <wh/assets/text/language.hh>
#include <wh/controls/focus/focus_stack.hh>
#include <wh/controls/panel/weapon_panel.hh>
#include <wh/game/match/match_look.hh>
#include <wh/ids/weapon.hh>
#include <wh/math/fixed.hh>
#include <wh/renderer/art/ui_palette.hh>
#include <wh/renderer/list/image_id.hh>
#include <wh/renderer/match_view/hud/weapon_panel.hh>
#include <wh/renderer/match_view/text/text_image.hh>
#include <wh/renderer/raster/indexed_surface.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/settings.hh>

#include <support/synthetic_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

using wh::assets::BASE_LANGUAGE;
using wh::controls::WeaponPanel;
using wh::game::MatchResources;
using wh::game::PanelPicture;
using wh::math::Fixed;
using wh::testing::SyntheticMatch;

constexpr std::int32_t SCREEN_WIDTH = 640;

// Text drawn as nothing, each character a pixel on.
class NoText final : public wh::renderer::match_view::TextDriver {
public:
    std::optional<Drawn> draw_string(std::int32_t /*font*/, wh::renderer::IndexedSurface& /*surface*/,
                                     std::int32_t /*x*/, std::int32_t /*y*/, std::string_view text) override {
        return Drawn{.stopped_at = static_cast<std::int32_t>(text.size()), .width = 0, .height = 0};
    }

    std::optional<std::int32_t> char_advance(std::int32_t /*font*/, std::uint8_t /*character*/) override { return 1; }
};

// The synthetic match's resources, and this machine's weapon panel on it,
// every alliance's as a recording's is, opened and brought up to date.
struct OpenPanel {
    OpenPanel()
        : resources(MatchResources::load(match.folder(), BASE_LANGUAGE, std::vector(match.land_dat),
                                         match.built->settings, SCREEN_WIDTH)
                        .value()) {
        const wh::sim::MatchState& state = match.built->state;
        panel.start(state, wh::sim::SPECTATOR_PLAYER, true, resources->panel_line_height());
        panel.set_team(state, 1);
        panel.open_panel(pointer);
        panel.update(state, wh::sim::SPECTATOR_PLAYER, true, Fixed::ONE_RAW);
    }

    SyntheticMatch match;
    std::unique_ptr<MatchResources> resources;
    WeaponPanel panel;
    wh::controls::FocusStack pointer;
};

}  // namespace

TEST_CASE("the weapon panel's picture gives the panel's slide target, which the teams' strips slide by", "[game]") {
    OpenPanel open;
    CHECK(open.resources->panel_slide_target() == 0);
    REQUIRE_FALSE(open.resources->follow_panel(open.match.built->state, open.panel, open.pointer));
    REQUIRE(open.panel.slide_target() != 0);
    CHECK(open.resources->panel_slide_target() == open.panel.slide_target());
}

TEST_CASE("the weapon panel's cell under the pointer is framed in its picture", "[game]") {
    OpenPanel open;
    const wh::sim::MatchState& state = open.match.built->state;
    // Each of the UI's colours its own, so a frame shows on the cell.
    wh::renderer::UiPalette colours{};
    std::iota(colours.begin(), colours.end(), 1);
    PanelPicture picture({.ui = colours,
                          .sprites = &open.resources->art().banks.sprites,
                          .art = &open.resources->art().panel,
                          .util_label = "Util",
                          .weapon_names = open.resources->language().weapon_names(),
                          .line_height = open.resources->panel_line_height()});
    NoText text;
    REQUIRE_FALSE(picture.follow(state, open.panel, open.pointer, text));
    const std::vector<std::uint8_t> before(picture.picture().pixels().begin(), picture.picture().pixels().end());

    // The first row's first weapon.
    const wh::controls::WeaponGrid& grid = open.panel.grid();
    REQUIRE(grid.row_count > 0);
    const auto first =
        std::ranges::find_if(grid.cells[0], [](wh::ids::Weapon weapon) { return weapon != wh::ids::Weapon::NONE; });
    REQUIRE(first != grid.cells[0].end());
    const wh::controls::PanelCell cell{.column = static_cast<std::int32_t>(first - grid.cells[0].begin()), .row = 0};
    open.panel.point_at(cell);
    REQUIRE_FALSE(picture.follow(state, open.panel, open.pointer, text));

    // The cell's square, by its middle in the panel's fixed point.
    const auto [middle_x, middle_y] = open.panel.cell_center(cell);
    const std::int32_t centre_x = Fixed::from_raw(middle_x).whole();
    const std::int32_t centre_y = Fixed::from_raw(middle_y).whole();
    const std::int32_t half = WeaponPanel::CELL_SIZE / 2;
    std::size_t changed = 0;
    for (std::int32_t y = centre_y - half; y <= centre_y + half; ++y) {
        for (std::int32_t x = centre_x - half; x <= centre_x + half; ++x) {
            const std::size_t at =
                (static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.picture().stride())) +
                static_cast<std::size_t>(x);
            if (before.at(at) != picture.picture().at(x, y)) {
                ++changed;
            }
        }
    }

    CHECK(changed > 0);
}

namespace {

// Text drawn as nothing, each string kept.
class KeptText final : public wh::renderer::match_view::TextDriver {
public:
    std::optional<Drawn> draw_string(std::int32_t /*font*/, wh::renderer::IndexedSurface& /*surface*/,
                                     std::int32_t /*x*/, std::int32_t /*y*/, std::string_view text) override {
        drawn.emplace_back(text);
        return Drawn{.stopped_at = static_cast<std::int32_t>(text.size()), .width = 0, .height = 0};
    }

    std::optional<std::int32_t> char_advance(std::int32_t /*font*/, std::uint8_t /*character*/) override { return 1; }

    std::vector<std::string> drawn;
};

}  // namespace

TEST_CASE("a Bait & Tackle match's panel labels its own rows and names its weapons", "[game][bt weapons]") {
    OpenPanel open;
    wh::sim::MatchState& state = open.match.built->state;
    state.setup.bt.on = true;
    const auto boomerang = wh::ids::bt_weapon_index(wh::ids::Weapon::BOOMERANG);
    for (auto& inventory : state.bt.inventories) {
        inventory.counts[boomerang] = 2;
        inventory.delays[boomerang] = 1;
    }

    open.panel.rebuild(state, wh::sim::SPECTATOR_PLAYER, true);
    PanelPicture picture({.ui = {},
                          .sprites = &open.resources->art().banks.sprites,
                          .art = &open.resources->art().panel,
                          .util_label = "Util",
                          .weapon_names = open.resources->language().weapon_names(),
                          .line_height = open.resources->panel_line_height()});
    KeptText text;
    REQUIRE_FALSE(picture.follow(state, open.panel, open.pointer, text));
    CHECK(std::ranges::contains(text.drawn, "B&T"));

    const wh::controls::WeaponGrid& grid = open.panel.grid();
    const auto row = static_cast<std::size_t>(grid.row_count - 1);
    REQUIRE(grid.cells[row][0] == wh::ids::Weapon::BOOMERANG);
    open.panel.point_at({.column = 0, .row = static_cast<std::int32_t>(row)});
    text.drawn.clear();
    REQUIRE_FALSE(picture.follow(state, open.panel, open.pointer, text));
    // Its name with its delay, and its count, from Bait & Tackle's stock.
    CHECK(std::ranges::contains(text.drawn, "Boomerang(1)"));
    CHECK(std::ranges::contains(text.drawn, "x2"));
}

TEST_CASE("the weapon panel is shown as large as is wanted, its pointer at the same place on it", "[game]") {
    using wh::game::PanelSize;
    OpenPanel open;
    PanelPicture picture({.ui = open.resources->art().ui,
                          .sprites = &open.resources->art().banks.sprites,
                          .art = &open.resources->art().panel,
                          .util_label = "Util",
                          .weapon_names = open.resources->language().weapon_names(),
                          .line_height = open.resources->panel_line_height()});
    constexpr wh::renderer::ImageId IMAGE{7};
    CHECK_FALSE(picture.scene(IMAGE, {.size = PanelSize::LARGE, .width = 1920, .height = 1080}));

    NoText text;
    REQUIRE_FALSE(picture.follow(open.match.built->state, open.panel, open.pointer, text));
    const std::int32_t width = open.panel.width();
    const std::int32_t height = open.panel.height();
    // What is shown on a view of this height; nothing is no size at all.
    const auto scene = [&picture](PanelSize size, std::int32_t view_height) {
        return picture.scene(IMAGE, {.size = size, .width = 1920, .height = view_height})
            .value_or(wh::renderer::match_view::WeaponPanelScene{});
    };

    const auto small = scene(PanelSize::SMALL, 1080);
    CHECK(small.width == width);
    CHECK(small.height == height);
    CHECK(small.cursor_x == open.panel.cursor_x());
    CHECK(&picture.shown_picture() == &picture.picture());

    const auto large = scene(PanelSize::LARGE, 1080);
    CHECK(large.image == IMAGE);
    CHECK(large.width == 2 * width);
    CHECK(large.height == 2 * height);
    CHECK(large.cursor_x == 2 * open.panel.cursor_x());
    CHECK(large.cursor_y == 2 * open.panel.cursor_y());
    for (std::int32_t y = 0; y < large.height; ++y) {
        for (std::int32_t x = 0; x < large.width; ++x) {
            REQUIRE(picture.shown_picture().at(x, y) == picture.picture().at(x / 2, y / 2));
        }
    }

    const auto medium = scene(PanelSize::MEDIUM, 1080);
    CHECK(medium.width == width * 3 / 2);
    CHECK(medium.height == height * 3 / 2);

    // A view too low for a large panel shows one that just fits it, and one
    // too low for WA's own shows WA's.
    const std::int32_t low = (height * 5 / 4) + wh::renderer::match_view::WEAPON_PANEL_FROM_BOTTOM;
    const auto fitted = scene(PanelSize::LARGE, low);
    CHECK(fitted.height > height);
    CHECK(fitted.height <= height * 5 / 4);
    const auto cramped = scene(PanelSize::LARGE, height);
    CHECK(cramped.height == height);
}

TEST_CASE("a larger weapon panel shows what was redrawn of it", "[game]") {
    using wh::game::PanelSize;
    OpenPanel open;
    wh::renderer::UiPalette colours{};
    std::iota(colours.begin(), colours.end(), 1);
    PanelPicture picture({.ui = colours,
                          .sprites = &open.resources->art().banks.sprites,
                          .art = &open.resources->art().panel,
                          .util_label = "Util",
                          .weapon_names = open.resources->language().weapon_names(),
                          .line_height = open.resources->panel_line_height()});
    NoText text;
    const wh::game::PanelRoom room{.size = PanelSize::LARGE, .width = 1920, .height = 1080};
    REQUIRE_FALSE(picture.follow(open.match.built->state, open.panel, open.pointer, text));
    REQUIRE(picture.scene(wh::renderer::ImageId{7}, room));
    const std::vector<std::uint8_t> before(picture.shown_picture().pixels().begin(),
                                           picture.shown_picture().pixels().end());

    open.panel.point_at({.column = 0, .row = 0});
    REQUIRE_FALSE(picture.follow(open.match.built->state, open.panel, open.pointer, text));
    REQUIRE(picture.scene(wh::renderer::ImageId{7}, room));
    CHECK_FALSE(std::ranges::equal(before, picture.shown_picture().pixels()));
}
