// SPDX-License-Identifier: GPL-3.0-or-later
// wh::renderer::match_view's picture of the weapon panel's crafting tab: the
// tabs, the parts, each weapon's cell, the lines about the one chosen, the
// buttons, and the alliances' row.
#include <wh/renderer/match_view/hud/crafting_panel_picture.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using wh::ids::Weapon;
using wh::renderer::ImageView;
using wh::renderer::IndexedSurface;
using wh::renderer::match_view::CraftingCell;
using wh::renderer::match_view::CraftingPanelScene;
using wh::renderer::match_view::TextDriver;
using wh::renderer::match_view::WeaponIcons;
using wh::renderer::match_view::WeaponPanelError;
using wh::renderer::match_view::WeaponPanelLook;

namespace {

constexpr std::int32_t UTILITY = 41;
constexpr std::int32_t GRID = 46;
constexpr std::int32_t BACKDROP = 47;
constexpr std::int32_t HOVERED = 48;
constexpr std::int32_t ALLIANCE = 90;
constexpr std::array<std::int32_t, 10> COLOURS{40, UTILITY, 42, 43, 44, 45, GRID, BACKDROP, HOVERED, ALLIANCE};
constexpr std::uint8_t PLAIN_INK = 7;
constexpr std::uint8_t LIT_INK = 8;
constexpr std::uint8_t PART_INK = 60;  // the first part's, the others' after it
constexpr std::int32_t ICON_SIDE = 28;
constexpr std::int32_t PART_SIDE = 24;
constexpr std::size_t PARTS = 4;
constexpr std::int32_t WIDTH = 200;
constexpr std::int32_t HEIGHT = 240;

constexpr std::int32_t NAME_FONT = 15;
constexpr std::int32_t DIM_NAME_FONT = 16;
constexpr std::int32_t SMALL_FONT = 7;
constexpr std::int32_t REMARK_FONT = 8;
constexpr std::int32_t RED_FONT = 1;
constexpr std::int32_t RIGHT_ALIGNED = 0x20000;

struct Call {
    std::int32_t font = 0;
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::string text;
    friend bool operator==(const Call&, const Call&) = default;
};

// Each character a pixel on, drawn as nothing.
class KeptText final : public TextDriver {
public:
    std::vector<Call> drawn;
    std::int32_t missing_font = -1;

    std::optional<Drawn> draw_string(std::int32_t font, IndexedSurface& /*surface*/, std::int32_t x, std::int32_t y,
                                     std::string_view text) override {
        if (font == missing_font) {
            return std::nullopt;
        }

        drawn.push_back({.font = font, .x = x, .y = y, .text = std::string(text)});
        return Drawn{.stopped_at = 0, .width = static_cast<std::int32_t>(text.size()), .height = 1};
    }

    std::optional<std::int32_t> char_advance(std::int32_t /*font*/, std::uint8_t /*character*/) override { return 1; }
};

struct Fixture {
    std::vector<std::uint8_t> plain = square(ICON_SIDE, PLAIN_INK);
    std::vector<std::uint8_t> lit = square(ICON_SIDE, LIT_INK);
    std::array<std::vector<std::uint8_t>, PARTS> part_pixels;
    std::array<std::optional<ImageView>, PARTS> parts;
    std::vector<WeaponIcons> icons = std::vector<WeaponIcons>(4);
    WeaponPanelLook look;
    CraftingPanelScene scene;
    KeptText text;
    IndexedSurface picture{256, 480};

    static std::vector<std::uint8_t> square(std::int32_t side, std::uint8_t ink) {
        return std::vector<std::uint8_t>(static_cast<std::size_t>(side * side), ink);
    }

    static ImageView view(std::int32_t side, const std::vector<std::uint8_t>& pixels) {
        return {.width = side, .height = side, .stride = side, .pixels = pixels};
    }

    Fixture() {
        for (std::size_t part = 0; part < PARTS; ++part) {
            part_pixels.at(part) = square(PART_SIDE, static_cast<std::uint8_t>(PART_INK + part));
            // See-through in its last corner.
            part_pixels.at(part).back() = 0;
            parts.at(part) = view(PART_SIDE, part_pixels.at(part));
        }

        icons[1] = {.plain = view(ICON_SIDE, plain), .hovered = view(ICON_SIDE, lit)};
        icons[2] = {.plain = view(ICON_SIDE, plain)};
        look.colours = COLOURS;
        look.icons = icons;
        scene.width = WIDTH;
        scene.height = HEIGHT;
        scene.line_height = 10;
        scene.grid_top = 29;
        scene.rows = 1;
        scene.columns = 3;
        scene.weapons = {cell(4, 33), cell(33, 33)};
    }

    static CraftingCell cell(std::int32_t left, std::int32_t top) {
        return {.box = {.left = left, .top = top, .width = 24, .height = 24}, .kind = Weapon::BAZOOKA};
    }

    std::expected<void, WeaponPanelError> draw() {
        text.drawn.clear();
        return wh::renderer::match_view::draw_crafting_panel(scene, look, parts, picture, text);
    }

    [[nodiscard]] std::int32_t at(std::int32_t x, std::int32_t y) const { return picture.at(x, y); }

    [[nodiscard]] bool wrote(const Call& call) const { return std::ranges::contains(text.drawn, call); }
};

}  // namespace

TEST_CASE("the crafting tab's weapons each have a cell, lit, framed or hatched as the bench has them",
          "[weapon-panel][crafting]") {
    Fixture panel;
    REQUIRE(panel.draw().has_value());
    CHECK(panel.at(4, 33) == PLAIN_INK);
    CHECK(panel.at(5, 33) == PLAIN_INK);
    CHECK(panel.at(3, 40) == BACKDROP);
    // The grid's lines and the panel's border.
    CHECK(panel.at(100, 30) == GRID);
    CHECK(panel.at(100, 59) == GRID);
    CHECK(panel.at(30, 45) == GRID);
    CHECK(panel.at(0, 100) == GRID);
    CHECK(panel.at(100, HEIGHT - 1) == GRID);

    panel.scene.weapons[0].chosen = true;
    panel.scene.weapons[1].hovered = true;
    REQUIRE(panel.draw().has_value());
    CHECK(panel.at(3, 40) == UTILITY);
    CHECK(panel.at(4, 33) == PLAIN_INK);
    CHECK(panel.at(32, 40) == HOVERED);
    CHECK(panel.at(33, 33) == LIT_INK);

    // What the bench can't do is hatched, and never lit.
    panel.scene.weapons[1].off = true;
    REQUIRE(panel.draw().has_value());
    CHECK(panel.at(33, 33) == PLAIN_INK);
    CHECK(panel.at(34, 33) == BACKDROP);
    // What is on the bench has the gear over it.
    panel.scene.weapons[0].making = true;
    REQUIRE(panel.draw().has_value());
    CHECK(panel.at(4, 33) == PART_INK + 3);
    CHECK(panel.at(4 + PART_SIDE - 1, 33 + PART_SIDE - 1) == PLAIN_INK);

    // One with no lit icon stays plain, and one with none stays empty.
    panel.scene.weapons = {Fixture::cell(4, 33), Fixture::cell(33, 33)};
    panel.scene.weapons[0].kind = static_cast<Weapon>(2);
    panel.scene.weapons[0].hovered = true;
    panel.scene.weapons[1].kind = static_cast<Weapon>(3);
    REQUIRE(panel.draw().has_value());
    CHECK(panel.at(4, 33) == PLAIN_INK);
    CHECK(panel.at(33, 33) == BACKDROP);
}

TEST_CASE("the crafting tab writes the parts held, what is pointed at, and what the chosen one is",
          "[weapon-panel][crafting]") {
    Fixture panel;
    panel.scene.pages = {{.name = "Weapons", .tab = {.width = 88, .height = 29}},
                         {.name = "Crafting", .tab = {.left = 88, .width = 88, .height = 29}, .shown = true}};
    panel.scene.hovered_page = 0;
    panel.scene.parts = {{.box = {.left = 180}, .held = {.part = 1, .count = 12}}};
    panel.scene.named = {.box = {.left = 6, .top = 70, .width = 180, .height = 10}, .text = "Grenade", .end = "x3"};
    panel.scene.chosen = {.box = {.left = 90, .top = 90, .width = 12, .height = 34}, .text = "Prod", .end = {}};
    panel.scene.about = "Two Prods in averylongword one";
    panel.scene.status = {.box = {.left = 6, .top = 170, .width = 180, .height = 12}, .text = "Free", .end = {}};
    REQUIRE(panel.draw().has_value());
    CHECK(panel.wrote({.font = DIM_NAME_FONT, .x = 40, .y = 8, .text = "Weapons"}));
    CHECK(panel.wrote({.font = NAME_FONT, .x = 128, .y = 8, .text = "Crafting"}));
    CHECK(panel.at(3, 10) == HOVERED);
    CHECK(panel.at(180, 3) == PART_INK + 1);
    CHECK(panel.wrote({.font = SMALL_FONT, .x = 205, .y = 14, .text = "12"}));
    CHECK(panel.wrote({.font = NAME_FONT, .x = 6, .y = 70, .text = "Grenade"}));
    CHECK(panel.wrote({.font = NAME_FONT | RIGHT_ALIGNED, .x = 186, .y = 70, .text = "x3"}));
    CHECK(panel.wrote({.font = SMALL_FONT, .x = 6, .y = 170, .text = "Free"}));
    // Broken between words; a word too long for a line has one of its own.
    CHECK(panel.wrote({.font = REMARK_FONT, .x = 90, .y = 100, .text = "Two Prods in"}));
    CHECK(panel.wrote({.font = REMARK_FONT, .x = 90, .y = 112, .text = "averylongword"}));
    CHECK(panel.wrote({.font = REMARK_FONT, .x = 90, .y = 124, .text = "one"}));

    // A space before the first word is no place to break at.
    panel.scene.about = " averylongword";
    REQUIRE(panel.draw().has_value());
    CHECK(panel.wrote({.font = REMARK_FONT, .x = 90, .y = 100, .text = " averylongword"}));
}

TEST_CASE("the crafting tab with no weapons has no lines between them, and draws no part there isn't",
          "[weapon-panel][crafting]") {
    Fixture panel;
    REQUIRE(panel.draw().has_value());
    CHECK(panel.at(30, 40) == GRID);
    panel.scene.weapons = {};
    panel.scene.parts = {{.box = {.left = 180}, .held = {.part = PARTS, .count = 12}}};
    REQUIRE(panel.draw().has_value());
    CHECK(panel.at(30, 40) == BACKDROP);
    CHECK(panel.at(180, 3) == BACKDROP);
    CHECK(panel.wrote({.font = SMALL_FONT, .x = 205, .y = 14, .text = "12"}));
}

TEST_CASE("the crafting tab's buttons show what each takes or gives, and why one is off", "[weapon-panel][crafting]") {
    Fixture panel;
    panel.scene.buttons = {{.box = {.left = 4, .top = 100, .width = 90, .height = 28},
                            .label = "Craft",
                            .parts = {{.part = 0, .count = 4}, {.part = 3, .count = 2, .too_few = true}},
                            .off = true,
                            .note_box = {.left = 6, .top = 130, .width = 90, .height = 12},
                            .note = "Not enough parts"},
                           {.box = {.left = 100, .top = 100, .width = 90, .height = 28},
                            .label = "Dismantle",
                            .parts = {},
                            .hovered = true,
                            .note_box = {},
                            .note = {}}};
    REQUIRE(panel.draw().has_value());
    CHECK(panel.wrote({.font = DIM_NAME_FONT, .x = 10, .y = 107, .text = "Craft"}));
    CHECK(panel.wrote({.font = NAME_FONT, .x = 106, .y = 107, .text = "Dismantle"}));
    CHECK(panel.wrote({.font = REMARK_FONT, .x = 6, .y = 130, .text = "Not enough parts"}));
    CHECK(panel.at(4, 110) == GRID);
    CHECK(panel.at(93, 110) == GRID);
    CHECK(panel.at(100, 110) == HOVERED);
    // The first part after the label, the second a pitch on, in red.
    CHECK(panel.at(23, 102) == PART_INK);
    CHECK(panel.at(59, 102) == PART_INK + 3);
    CHECK(panel.wrote({.font = SMALL_FONT, .x = 48, .y = 113, .text = "4"}));
    CHECK(panel.wrote({.font = RED_FONT, .x = 84, .y = 113, .text = "2"}));

    // Without the parts' pictures their counts are there still.
    panel.parts = {};
    REQUIRE(panel.draw().has_value());
    CHECK(panel.at(23, 102) == BACKDROP);
    CHECK(panel.wrote({.font = SMALL_FONT, .x = 48, .y = 113, .text = "4"}));
}

TEST_CASE("the crafting tab keeps the alliances' row at its bottom", "[weapon-panel][crafting]") {
    Fixture panel;
    panel.scene.tab_pitch = 40;
    panel.scene.alliance_colours = {9, 9};
    REQUIRE(panel.draw().has_value());
    CHECK(panel.at(10, HEIGHT - 10) == BACKDROP);
    panel.scene.multiple_alliances = true;
    REQUIRE(panel.draw().has_value());
    CHECK(panel.at(10, HEIGHT - 10) == ALLIANCE);
    CHECK(panel.at(3, HEIGHT - 10) == BACKDROP);
    panel.scene.hovered_alliance = 1;
    REQUIRE(panel.draw().has_value());
    CHECK(panel.at(43, HEIGHT - 10) == HOVERED);
    panel.scene.alliance_colours = {9, 99};
    CHECK(panel.draw() == std::unexpected(WeaponPanelError::COLOUR_OUTSIDE));
}

TEST_CASE("a crafting tab that can't be drawn whole says the first reason and draws the rest",
          "[weapon-panel][crafting]") {
    Fixture panel;
    panel.scene.status = {.box = {.left = 6, .top = 170}, .text = "Free", .end = {}};
    panel.scene.weapons[0].kind = static_cast<Weapon>(100);
    CHECK(panel.draw() == std::unexpected(WeaponPanelError::KIND_OUTSIDE));
    CHECK(panel.at(33, 33) == PLAIN_INK);
    CHECK(panel.wrote({.font = SMALL_FONT, .x = 6, .y = 170, .text = "Free"}));
    panel.text.missing_font = SMALL_FONT;
    CHECK(panel.draw() == std::unexpected(WeaponPanelError::KIND_OUTSIDE));
    panel.scene.weapons[0].kind = Weapon::BAZOOKA;
    CHECK(panel.draw() == std::unexpected(WeaponPanelError::TEXT_NO_FONT));

    // Too few colours, and pictures that are not what they say.
    panel.text.missing_font = -1;
    panel.parts[0] = ImageView{.width = PART_SIDE, .height = PART_SIDE, .stride = PART_SIDE, .pixels = {}};
    panel.scene.parts = {{.box = {.left = 100}, .held = {.part = 0, .count = 1}}};
    CHECK(panel.draw() == std::unexpected(WeaponPanelError::ICON_OUTSIDE));
    panel.look.colours = std::span(COLOURS).first(8);
    CHECK(panel.draw() == std::unexpected(WeaponPanelError::COLOUR_OUTSIDE));
}
