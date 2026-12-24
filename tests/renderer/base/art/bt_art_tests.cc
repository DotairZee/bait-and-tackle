// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/assets/pictures/rgb.hh>
#include <wh/renderer/art/bt_art.hh>

#include <support/image_record.hh>
#include <support/sprite_record.hh>
#include <support/test_archive.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <utility>
#include <variant>
#include <vector>

using wh::assets::PaletteRegistry;
using wh::assets::Rgb;
using wh::ids::BtSprite;
using wh::ids::Weapon;
using wh::renderer::PanelArt;
using wh::renderer::SpriteKind;
using wh::renderer::SpriteSet;
using wh::renderer::testing::FrameRecord;
using wh::renderer::testing::image_record;
using wh::renderer::testing::sprite_record;
using wh::renderer::testing::test_archive;

namespace {

// sprite_record's nine colours, a little off, as a packer's cut leaves them.
std::vector<Rgb> sprite_colours() {
    std::vector<Rgb> colours;
    for (std::uint8_t colour = 1; colour <= 9; ++colour) {
        colours.push_back({.red = colour,
                           .green = static_cast<std::uint8_t>(colour * 7),
                           .blue = static_cast<std::uint8_t>(colour * 13)});
    }

    return colours;
}

// A bank holding sprite_record's colours, the way the game's own art
// leaves it before bt.dir loads.
PaletteRegistry full_bank() {
    PaletteRegistry bank(1, 105);
    for (const Rgb colour : sprite_colours()) {
        static_cast<void>(bank.find_or_add(
            {.red = static_cast<std::uint8_t>(colour.red + 2), .green = colour.green, .blue = colour.blue}));
    }

    return bank;
}

std::vector<std::uint8_t> two_by_one() {
    return sprite_record(2, 1, {FrameRecord{.left = 0, .top = 0, .right = 2, .bottom = 1, .pixels = {1, 9}}});
}

std::vector<std::uint8_t> icon() { return image_record(2, 1, {{.red = 200, .green = 0, .blue = 0}}, {1, 0}); }

}  // namespace

TEST_CASE("bt.dir's sprites take their own ids past the game's, and its icons cover each new kind", "[bt art]") {
    std::set<std::uint16_t> ids;
    for (const auto& file : wh::renderer::bt_sprite_files()) {
        const auto id = std::to_underlying(file.id);
        CHECK(id >= wh::ids::FIRST_BT_SPRITE);
        CHECK(id <= wh::ids::LAST_BT_SPRITE);
        ids.insert(id);
    }

    CHECK(ids.size() == wh::ids::LAST_BT_SPRITE - wh::ids::FIRST_BT_SPRITE + 1);
    std::set<Weapon> kinds;
    for (const auto& icon : wh::renderer::bt_weapon_icons()) {
        CHECK(wh::ids::bt_weapon(icon.kind));
        kinds.insert(icon.kind);
    }

    CHECK(kinds.size() == wh::ids::BT_KIND_COUNT);
}

TEST_CASE("a record's colours become the bank's nearest, and a short record stays as it is", "[bt art]") {
    PaletteRegistry bank(1, 105);
    static_cast<void>(bank.find_or_add({.red = 250, .green = 0, .blue = 0}));
    static_cast<void>(bank.find_or_add({.red = 0, .green = 0, .blue = 250}));
    const std::vector<std::uint8_t> record =
        image_record(2, 1, {{.red = 200, .green = 10, .blue = 0}, {.red = 0, .green = 30, .blue = 180}}, {1, 2});
    const std::vector<std::uint8_t> snapped = wh::renderer::nearest_colours(record, bank);
    REQUIRE(snapped.size() == record.size());
    CHECK(std::vector(snapped.begin() + 12, snapped.begin() + 18) == std::vector<std::uint8_t>{250, 0, 0, 0, 0, 250});
    CHECK(std::equal(snapped.begin() + 18, snapped.end(), record.begin() + 18));

    // Cut short in its second colour, the first is still matched.
    const std::vector<std::uint8_t> cut(record.begin(), record.begin() + 16);
    const std::vector<std::uint8_t> cut_snapped = wh::renderer::nearest_colours(cut, bank);
    CHECK(std::vector(cut_snapped.begin() + 12, cut_snapped.end()) == std::vector<std::uint8_t>{250, 0, 0, 0});
    // Too short for any colour, or with an empty bank, it stays as it is.
    const std::vector<std::uint8_t> header(record.begin(), record.begin() + 8);
    CHECK(wh::renderer::nearest_colours(header, bank) == header);
    CHECK(wh::renderer::nearest_colours(record, PaletteRegistry(1, 105)) == record);
}

TEST_CASE("bt.dir's sprites and icons load in the bank's own colours, adding none", "[bt art]") {
    const auto bt = test_archive({{.name = "boomerang.spr", .record = two_by_one()},
                                  {.name = "lo\\boomerang.img", .record = icon()},
                                  {.name = "hi\\boomerang.img", .record = icon()},
                                  {.name = "lo\\blackhole.img", .record = {1, 2, 3}},
                                  {.name = "hi\\blackhole.img", .record = icon(), .extra_size = 0x100000}});
    PaletteRegistry bank = full_bank();
    REQUIRE(bank.find_or_add({.red = 210, .green = 0, .blue = 0}).has_value());
    const std::size_t before = bank.added().size();
    SpriteSet sprites;
    const auto panel = std::make_unique<PanelArt>();
    REQUIRE(wh::renderer::load_bt_art(bt, bank, sprites, *panel).has_value());
    CHECK(bank.added().size() == before);
    CHECK(sprites.kind(std::to_underlying(BtSprite::BOOMERANG)) == SpriteKind::STATIC);
    // What bt.dir lacks stays out.
    CHECK(sprites.kind(std::to_underlying(BtSprite::STICKY)) == SpriteKind::NONE);
    const auto frame = sprites.static_frame(std::to_underlying(BtSprite::BOOMERANG), 0);
    REQUIRE(frame.has_value());
    CHECK(frame.value().pixels.width == 2);
    const auto& boomerang = panel->weapons.at(wh::ids::weapon_index(Weapon::BOOMERANG));
    REQUIRE(boomerang.low.has_value());
    CHECK(boomerang.high.has_value());
    CHECK(bank.colour(boomerang.low.value().pixel(0, 0)) == Rgb{.red = 210, .green = 0, .blue = 0});
    // An icon that does not read, or whose record is past the file, is left
    // out.
    CHECK_FALSE(panel->weapons.at(wh::ids::weapon_index(Weapon::BLACK_HOLE_GRENADE)).low.has_value());
    CHECK_FALSE(panel->weapons.at(wh::ids::weapon_index(Weapon::BLACK_HOLE_GRENADE)).high.has_value());
}

TEST_CASE("bt.dir's crafting art loads beside the weapons', which keep none for the two utilities", "[bt art]") {
    const auto bt = test_archive({{.name = "lo\\doubletime.img", .record = icon()},
                                  {.name = "hi\\crateshower.img", .record = icon()},
                                  {.name = "hi\\part-fuse.img", .record = icon()}});
    PaletteRegistry bank = full_bank();
    SpriteSet sprites;
    const auto panel = std::make_unique<PanelArt>();
    REQUIRE(wh::renderer::load_bt_art(bt, bank, sprites, *panel).has_value());
    CHECK(panel->crafting.double_time.low.has_value());
    CHECK_FALSE(panel->crafting.double_time.high.has_value());
    CHECK(panel->crafting.crate_shower.high.has_value());
    CHECK_FALSE(panel->weapons.at(wh::ids::weapon_index(Weapon::DOUBLE_TIME)).low.has_value());
    CHECK_FALSE(panel->parts.at(0).has_value());
    CHECK(panel->parts.at(2).has_value());
}

TEST_CASE("a bt.dir sprite that does not register stops the loading with its id and why", "[bt art]") {
    const auto panel = std::make_unique<PanelArt>();
    PaletteRegistry bank = full_bank();

    SECTION("a record past the file") {
        const auto bt = test_archive({{.name = "sticky.spr", .record = two_by_one(), .extra_size = 0x100000}});
        SpriteSet sprites;
        const auto loaded = wh::renderer::load_bt_art(bt, bank, sprites, *panel);
        REQUIRE_FALSE(loaded.has_value());
        CHECK(loaded.error().id == std::to_underlying(BtSprite::STICKY));
        CHECK(std::holds_alternative<wh::assets::RecordError>(loaded.error().error));
    }

    SECTION("a record that is not a sprite") {
        const auto bt = test_archive({{.name = "vortex.spr", .record = {1, 2, 3}}});
        SpriteSet sprites;
        const auto loaded = wh::renderer::load_bt_art(bt, bank, sprites, *panel);
        REQUIRE_FALSE(loaded.has_value());
        CHECK(loaded.error().id == std::to_underlying(BtSprite::VORTEX));
        CHECK(std::holds_alternative<wh::assets::SpriteError>(loaded.error().error));
    }

    SECTION("a frame that does not decode") {
        const auto bt = test_archive(
            {{.name = "buffalo.spr",
              .record = sprite_record(
                  2, 1, {FrameRecord{.left = 0, .top = 0, .right = 2, .bottom = 1, .pixels = {1, 9}}}, 0, 0x1000)}});
        SpriteSet sprites;
        const auto loaded = wh::renderer::load_bt_art(bt, bank, sprites, *panel);
        REQUIRE_FALSE(loaded.has_value());
        CHECK(loaded.error().id == std::to_underlying(BtSprite::BUFFALO));
        CHECK(std::holds_alternative<wh::assets::SpriteError>(loaded.error().error));
    }

    SECTION("an id already taken") {
        const auto bt = test_archive({{.name = "sentry.spr", .record = two_by_one()}});
        SpriteSet sprites;
        REQUIRE(wh::renderer::load_bt_art(bt, bank, sprites, *panel).has_value());
        const auto loaded = wh::renderer::load_bt_art(bt, bank, sprites, *panel);
        REQUIRE_FALSE(loaded.has_value());
        CHECK(loaded.error().id == std::to_underlying(BtSprite::SENTRY));
        CHECK(std::get<wh::renderer::SpriteSetError>(loaded.error().error) ==
              wh::renderer::SpriteSetError::ALREADY_REGISTERED);
    }
}
