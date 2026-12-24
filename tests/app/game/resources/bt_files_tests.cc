// SPDX-License-Identifier: GPL-3.0-or-later
// wh::game's bt.dir: Bait & Tackle's own art and sounds, opened from the art
// folder beside the program, its records read by name for the match's sound.
#include <resources/bt_files.hh>

#include <wh/assets/pictures/image.hh>
#include <wh/assets/pictures/palette_registry.hh>
#include <wh/audio/bank/classic_bank.hh>
#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/renderer/art/bt_art.hh>
#include <wh/renderer/art/hud_art.hh>
#include <wh/renderer/driver/sprite_set.hh>

#include <support/temp_folder.hh>
#include <support/test_archive.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <memory>
#include <span>
#include <vector>

using wh::game::bt_sound_files;
using wh::game::open_bt_files;
using wh::renderer::testing::test_archive_bytes;
using wh::testing::TempFolder;

namespace {

void write(const std::filesystem::path& file, std::span<const std::uint8_t> bytes) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary)
        .write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// The least of an icon's 24 x 24 pixels in a panel's cell that are behind its
// weapon: Worship's totem, the largest, leaves 48.
constexpr int LEAST_BLACK = 45;

// How many of the pixels a panel's cell draws of an icon are `index`.
int count_in_cell(const wh::assets::Image& icon, std::uint8_t index) {
    constexpr std::int32_t FIRST = 4;
    constexpr std::int32_t END = 28;
    int count = 0;
    for (std::int32_t y = FIRST; y < END; ++y) {
        for (std::int32_t x = FIRST; x < END; ++x) {
            count += icon.pixel(x, y) == index ? 1 : 0;
        }
    }

    return count;
}

}  // namespace

TEST_CASE("bt.dir opens from art beside the program, and its sounds read by name", "[game][bt weapons]") {
    const TempFolder temp("wh-app-game-bt-files");
    write(temp.root() / "art" / "bt.dir",
          test_archive_bytes({{.name = "wav\\sticky-splat.wav", .record = {1, 2, 3}},
                              {.name = "wav\\sentry-shot.wav", .record = {4}, .extra_size = 0x100000}}));
    const auto bt = open_bt_files(temp.root());
    REQUIRE(bt.has_value());
    const auto files = bt_sound_files(bt.value());
    CHECK(files("wav\\sticky-splat.wav") == std::vector<std::uint8_t>{1, 2, 3});
    // A record bt.dir lacks, or one past its end, is a file not there.
    CHECK_FALSE(files("wav\\boomerang-whirl.wav").has_value());
    CHECK_FALSE(files("wav\\sentry-shot.wav").has_value());
}

TEST_CASE("without a bt.dir that reads, a match has none", "[game][bt weapons]") {
    const TempFolder temp("wh-app-game-bt-files");
    CHECK_FALSE(open_bt_files(temp.root()).has_value());
    const std::vector<std::uint8_t> junk{'n', 'o', 't', ' ', 'a', ' ', 'd', 'i', 'r'};
    write(temp.root() / "art" / "bt.dir", junk);
    CHECK_FALSE(open_bt_files(temp.root()).has_value());
    // The tests' own folder holds no art.
    CHECK_FALSE(open_bt_files().has_value());
}

#ifndef WH_APP_FILES_DIR
#error "WH_APP_FILES_DIR must name the app's own files"
#endif

TEST_CASE("the bt.dir the app ships holds every sprite, icon and sound of its weapons, and each reads",
          "[game][bt weapons]") {
    const auto bt = open_bt_files(WH_APP_FILES_DIR);
    REQUIRE(bt.has_value());

    // Its colours are matched to a bank as nearly full as the game's art
    // leaves it, adding none.
    wh::assets::PaletteRegistry bank(1, 105);
    const std::uint8_t black = bank.index_byte({.red = 0, .green = 0, .blue = 0});
    for (std::uint8_t level = 0; level < 100; ++level) {
        static_cast<void>(bank.find_or_add({.red = level, .green = static_cast<std::uint8_t>(2 * level), .blue = 90}));
    }

    const std::size_t colours = bank.added().size();
    wh::renderer::SpriteSet sprites;
    const auto panel = std::make_unique<wh::renderer::PanelArt>();
    REQUIRE(wh::renderer::load_bt_art(bt.value(), bank, sprites, *panel).has_value());
    CHECK(bank.added().size() == colours);
    for (std::uint16_t sprite = wh::ids::FIRST_BT_SPRITE; sprite <= wh::ids::LAST_BT_SPRITE; ++sprite) {
        CAPTURE(sprite);
        CHECK(sprites.kind(sprite) != wh::renderer::SpriteKind::NONE);
    }

    // Those the panel has of the game's own art too, for a match with crafting
    // on, which the crafting tab shows with all the others it can make.
    std::vector<const wh::renderer::WeaponIconPictures*> icons{&panel->crafting.double_time,
                                                               &panel->crafting.crate_shower};
    for (std::size_t index = 0; index < wh::ids::BT_WEAPON_COUNT + wh::ids::CRAFTED_WEAPON_COUNT; ++index) {
        icons.push_back(&panel->weapons.at(wh::ids::WEAPON_COUNT + index));
    }

    for (std::size_t index = 0; index < icons.size(); ++index) {
        CAPTURE(index);
        const wh::renderer::WeaponIconPictures& icon = *icons.at(index);
        REQUIRE(icon.low.has_value());
        REQUIRE(icon.high.has_value());
        // Black behind the weapon, as behind the game's: on a square of
        // another colour it reads as one that can't be chosen.
        CHECK(icon.low.value().pixel(0, 0) == black);
        CHECK(icon.high.value().pixel(0, 0) == black);
        CHECK(count_in_cell(icon.low.value(), black) >= LEAST_BLACK);
        CHECK(count_in_cell(icon.high.value(), black) >= LEAST_BLACK);
    }

    for (const auto& part : panel->parts) {
        REQUIRE(part.has_value());
        CHECK(part.value().width == 24);
        CHECK(part.value().height == 24);
    }

    const auto files = bt_sound_files(bt.value());
    for (std::uint16_t sound = wh::ids::FIRST_BT_SOUND; sound <= wh::ids::LAST_BT_SOUND; ++sound) {
        CAPTURE(sound);
        const auto path = wh::audio::bt_sound_path(static_cast<wh::ids::BtSound>(sound));
        CHECK(wh::audio::load_sample(files(path)).load == wh::audio::SampleLoad::LOADED);
    }
}
