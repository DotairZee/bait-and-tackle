// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/renderer/art/held_poses.hh>

#include <support/sprite_record.hh>
#include <support/test_archive.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

using wh::assets::FrameRounding;
using wh::assets::PaletteRegistry;
using wh::ids::HELD_POSES;
using wh::ids::HELD_STANCES;
using wh::ids::PoseOrder;
using wh::ids::Sprite;
using wh::renderer::bare_pose;
using wh::renderer::load_held_poses;
using wh::renderer::PoseFrames;
using wh::renderer::SpriteKind;
using wh::renderer::SpriteSet;
using wh::renderer::StaticSprite;
using wh::renderer::testing::FrameRecord;
using wh::renderer::testing::sprite_record;
using wh::renderer::testing::StoredRecord;
using wh::renderer::testing::test_archive;

namespace {

// The worms here are 4 by 1 pixels: the body 1, the hand 2, and a weapon of
// its own colour, 3 and up, between them.
constexpr std::int16_t WIDTH = 4;
constexpr std::uint8_t BODY = 1;
constexpr std::uint8_t HAND = 2;
constexpr std::uint8_t OURS = 9;

std::array<bool, 256> worm_colours() {
    std::array<bool, 256> worm{};
    worm[0] = worm[BODY] = worm[HAND] = true;
    return worm;
}

FrameRecord frame(std::vector<std::uint8_t> pixels) {
    return {.left = 0,
            .top = 0,
            .right = static_cast<std::int16_t>(pixels.size()),
            .bottom = 1,
            .pixels = std::move(pixels)};
}

PoseFrames pose(std::vector<std::uint8_t> pixels) {
    return {.width = WIDTH, .height = 1, .frames = {std::move(pixels)}};
}

// The Flame Thrower's red in its own poses' files, which bring a green too:
// the bank's tenth and eleventh colours.
constexpr std::uint8_t RED_IN_FILE = 5;
constexpr std::uint8_t RED = 10;
constexpr std::uint8_t GREEN = 11;

// How fast the poses an overlay stands in for play.
constexpr std::uint32_t OVERLAID_RATE = 0x555;

void add(SpriteSet& sprites, PaletteRegistry& bank, std::uint32_t id, const std::vector<FrameRecord>& frames,
         std::uint32_t rate = 0x100, bool red = false) {
    std::vector<std::uint8_t> record = sprite_record(WIDTH, 1, frames, 1, 0, rate);
    if (red) {
        constexpr std::size_t RED_AT = 12 + (3 * (RED_IN_FILE - 1));
        // A pink after them is no red of its.
        std::ranges::copy(std::array<std::uint8_t, 9>{200, 20, 10, 25, 190, 10, 200, 20, 250},
                          record.begin() + static_cast<std::ptrdiff_t>(RED_AT));
    }

    auto sprite = wh::assets::read_sprite(record, bank);
    REQUIRE(sprite.has_value());
    auto decoded = StaticSprite::decode(std::move(*sprite), FrameRounding::ROUND);
    REQUIRE(decoded.has_value());
    REQUIRE(sprites.add_static(id, std::move(*decoded)).has_value());
}

// The game's poses, each with its weapon in its second pixel; `without` is
// left out.
SpriteSet game_poses(PaletteRegistry& bank, std::optional<Sprite> without = std::nullopt) {
    constexpr std::array DRAWS{Sprite::WGRNLNK, Sprite::WCLSLNK, Sprite::WBANLNK, Sprite::WPBMLNK,
                               Sprite::WHGRLNK, Sprite::WDYNLNK, Sprite::WVASLNK, Sprite::WMINLNK};
    constexpr std::array AIMS{Sprite::WTHRGRN, Sprite::WTHRCLS, Sprite::WTHRBAN, Sprite::WTHRPBM, Sprite::WTHRHGR};
    SpriteSet sprites;
    for (std::uint32_t stance = 0; stance < HELD_STANCES; ++stance) {
        const auto each = [&](Sprite first, const std::vector<FrameRecord>& frames, std::uint32_t rate = 0x100) {
            if (first != without) {
                add(sprites, bank, std::to_underlying(first) + stance, frames, rate);
            }
        };
        std::uint8_t weapon = 3;
        for (const Sprite first : DRAWS) {
            each(first, {frame({BODY, BODY, 0, 0}), frame({BODY, weapon, HAND, 0})}, 0x777);
            weapon = weapon == 8 ? 3 : static_cast<std::uint8_t>(weapon + 1);
        }

        weapon = 3;
        for (const Sprite first : AIMS) {
            each(first, {frame({BODY, weapon++, 0, HAND})});
        }

        if (without != Sprite::WFLM) {
            add(sprites, bank, std::to_underlying(Sprite::WFLM) + stance, {frame({BODY, RED_IN_FILE, 0, HAND})}, 0x100,
                true);
        }

        add(sprites, bank, std::to_underlying(Sprite::WFLMLNK) + stance, {frame({BODY, RED_IN_FILE, HAND, 0})}, 0x100,
            true);
        each(Sprite::WTHROW, {frame({BODY, HAND, 0, 0})});
        // The poses the overlays go over, and those they stand in for.
        for (const Sprite first : {Sprite::WHGNLNK, Sprite::WHANDG, Sprite::WPRDLNK, Sprite::WPROD, Sprite::WPRDBK2}) {
            each(first, {frame({BODY, 0, 0, 0}), frame({BODY, BODY, 0, 0})}, OVERLAID_RATE);
        }

        for (const Sprite first : {Sprite::WBAZLNK, Sprite::WBAZ, Sprite::WAXELNK, Sprite::WAXELK2, Sprite::WAXESWN,
                                   Sprite::WAXEBAK, Sprite::WUZILNK, Sprite::WUZI, Sprite::WUZIF}) {
            each(first, {frame({BODY, HAND, 3, 0})}, OVERLAID_RATE);
        }
    }

    return sprites;
}

constexpr std::array<std::string_view, 21> DRAWN{"boomerang",
                                                 "sticky-grenade",
                                                 "black-hole-grenade",
                                                 "sentry-gun",
                                                 "buffalo",
                                                 "gas-grenade",
                                                 "ferret",
                                                 "termite",
                                                 "totem",
                                                 "electromagnet",
                                                 "present",
                                                 "phone-battery",
                                                 "mole-grenade",
                                                 "whoopsie",
                                                 "flare",
                                                 "can",
                                                 "die",
                                                 "voodoo-doll",
                                                 "emp-grenade",
                                                 "charm",
                                                 "drone"};

// The strips drawn over a worm, but for the tongue's.
constexpr std::array<std::string_view, 23> OVERLAID{
    "teleport-gun-draw", "teleport-gun-aim", "stinger-draw",  "stinger-aim",  "tongue-draw", "chainsaw-draw",
    "chainsaw-hold",     "chainsaw-swing",   "chainsaw-back", "glove-draw",   "glove-out",   "glove-back",
    "spade-draw",        "spade-out",        "spade-back",    "cracker-draw", "cracker-out", "cracker-back",
    "virus-draw",        "virus-out",        "virus-back",    "luzi-draw",    "luzi-aim"};

// An overlay's strip is a pixel wider than the worm on each side, and draws
// on its last.
FrameRecord wide_frame() { return frame({0, 0, 0, 0, 0, OURS}); }

// bt.dir's strips: the kind's own colour in the second pixel, past where a
// game's weapon is in the first frame of drawing it.
std::vector<StoredRecord> strips() {
    constexpr std::array<std::string_view, 12> AIMED{"boomerang",   "sticky-grenade", "black-hole-grenade",
                                                     "gas-grenade", "phone-battery",  "mole-grenade",
                                                     "whoopsie",    "flare",          "can",
                                                     "die",         "voodoo-doll",    "emp-grenade"};
    std::vector<StoredRecord> stored;
    stored.reserve(DRAWN.size() + AIMED.size() + OVERLAID.size() + 1);
    for (const std::string_view name : DRAWN) {
        stored.push_back({.name = std::format("held\\{}-draw.spr", name),
                          .record = sprite_record(WIDTH, 1, {frame({0, 0, 0, 0}), frame({0, OURS, 0, 0})})});
    }

    for (const std::string_view name : AIMED) {
        // Cropped to its one pixel.
        stored.push_back(
            {.name = std::format("held\\{}-aim.spr", name),
             .record = sprite_record(WIDTH, 1, {{.left = 1, .top = 0, .right = 2, .bottom = 1, .pixels = {OURS}}})});
    }

    for (const std::string_view name : OVERLAID) {
        stored.push_back({.name = std::format("held\\{}.spr", name),
                          .record = sprite_record(WIDTH + 2, 1, {wide_frame(), wide_frame()})});
    }

    stored.push_back({.name = "held\\tongue-aim.spr", .record = sprite_record(WIDTH + 2, 1, {wide_frame()})});
    return stored;
}

StoredRecord& strip_of(std::vector<StoredRecord>& stored, std::string_view name) {
    return *std::ranges::find(stored, std::format("held\\{}.spr", name), &StoredRecord::name);
}

std::vector<std::uint8_t> shown(const SpriteSet& sprites, std::uint32_t id, std::size_t frame) {
    const StaticSprite* sprite = sprites.find_static(id);
    REQUIRE(sprite != nullptr);
    return wh::renderer::pose_frames(*sprite).frames.at(frame);
}

}  // namespace

TEST_CASE("the worm without a weapon is what its poses with different ones agree on", "[held poses]") {
    const auto worm = worm_colours();
    const std::vector<PoseFrames> poses{pose({BODY, 3, HAND, 0}), pose({BODY, BODY, HAND, 4}),
                                        pose({BODY, BODY, 5, 0})};
    CHECK(bare_pose(poses, worm) == pose({BODY, BODY, HAND, 0}));

    // Two weapons of one colour that is no worm's do not make a worm's pixel.
    const std::vector<PoseFrames> same{pose({BODY, BODY, 7, 0}), pose({BODY, BODY, 7, 0}), pose({BODY, BODY, HAND, 0}),
                                       pose({BODY, BODY, HAND, 0})};
    CHECK(bare_pose(same, worm) == pose({BODY, BODY, HAND, 0}));

    CHECK_FALSE(bare_pose({}, worm).has_value());
    const std::vector<PoseFrames> sizes{pose({BODY, 0, 0, 0}), {.width = 2, .height = 2, .frames = {{1, 1, 1, 1}}}};
    CHECK_FALSE(bare_pose(sizes, worm).has_value());
    const std::vector<PoseFrames> lengths{pose({BODY, 0, 0, 0}), {.width = WIDTH, .height = 1}};
    CHECK_FALSE(bare_pose(lengths, worm).has_value());
}

TEST_CASE("a pixel every weapon covers takes most of its neighbours' colour, from the edges in", "[held poses]") {
    const auto worm = worm_colours();
    // The middle of a 5 by 5 body, 3 by 3 pixels of it, is under each weapon.
    const auto covered_by = [](std::uint8_t weapon) {
        PoseFrames covered{.width = 5, .height = 5, .frames = {std::vector<std::uint8_t>(25, BODY)}};
        for (const std::size_t row : {1U, 2U, 3U}) {
            std::fill_n(covered.frames[0].begin() + static_cast<std::ptrdiff_t>(5 * row + 1), 3, weapon);
        }

        return covered;
    };
    const std::vector<PoseFrames> poses{covered_by(3), covered_by(4)};
    CHECK(bare_pose(poses, worm) ==
          PoseFrames{.width = 5, .height = 5, .frames = {std::vector<std::uint8_t>(25, BODY)}});

    // With too few pixels round it to go by it stays empty.
    const std::vector<PoseFrames> thin{pose({BODY, 3, HAND, 0}), pose({BODY, 4, HAND, 0})};
    CHECK(bare_pose(thin, worm) == pose({BODY, 0, HAND, 0}));
}

TEST_CASE("each of Bait & Tackle's own weapons goes in the hand of the player's own worms", "[held poses]") {
    PaletteRegistry bank(1, 105);
    SpriteSet sprites = game_poses(bank);
    const std::size_t colours = bank.added().size();
    CHECK(load_held_poses(test_archive(strips()), bank, sprites) == true);
    CHECK(bank.added().size() == colours);

    for (const auto& held : HELD_POSES) {
        for (std::uint32_t stance = 0; stance < HELD_STANCES; ++stance) {
            if (held.weapon == wh::ids::Weapon::GAS_PUMP) {
                // The game's own Flame Thrower, its red turned green.
                CHECK(shown(sprites, std::to_underlying(Sprite::WFLMLNK) + stance, 0) ==
                      std::vector<std::uint8_t>{BODY, RED, HAND, 0});
                CHECK(shown(sprites, held.first + stance, 0) == std::vector<std::uint8_t>{BODY, GREEN, HAND, 0});
                CHECK(shown(sprites, held.first + HELD_STANCES + stance, 0) ==
                      std::vector<std::uint8_t>{BODY, GREEN, 0, HAND});
                continue;
            }

            CAPTURE(held.first, stance);
            CHECK(shown(sprites, held.first + stance, 0) == std::vector<std::uint8_t>{BODY, BODY, 0, 0});
            CHECK(shown(sprites, held.first + stance, 1) == std::vector<std::uint8_t>{BODY, OURS, HAND, 0});
            // It plays as the game's own.
            const StaticSprite* draw = sprites.find_static(held.first + stance);
            CHECK(draw->sprite().animation_rate() == 0x777);
            CHECK(draw->sprite().playback() == 1);
            CHECK(draw->rounding() == FrameRounding::ROUND);
            if (held.aim) {
                CHECK(shown(sprites, held.first + HELD_STANCES + stance, 0) ==
                      std::vector<std::uint8_t>{BODY, OURS, 0, HAND});
            }
        }
    }

    for (std::size_t overlay = 0; overlay < wh::ids::HELD_OVERLAYS.size(); ++overlay) {
        const wh::ids::HeldOverlay& held = wh::ids::HELD_OVERLAYS.at(overlay);
        for (std::uint32_t stance = 0; stance < HELD_STANCES; ++stance) {
            CAPTURE(overlay, stance);
            const std::uint32_t id = wh::ids::overlay_sprite(overlay) + stance;
            const StaticSprite* drawn = sprites.find_static(id);
            REQUIRE(drawn != nullptr);
            // The worm in the strip's middle, the weapon over it, at the pace of
            // the pose it stands in for.
            const std::vector<std::uint8_t> first{0, BODY, 0, 0, 0, OURS};
            const std::vector<std::uint8_t> second{0, BODY, BODY, 0, 0, OURS};
            CHECK(drawn->sprite().animation_rate() == OVERLAID_RATE);
            if (held.under == Sprite::WTHROW) {
                CHECK(shown(sprites, id, 0) == std::vector<std::uint8_t>{0, BODY, HAND, 0, 0, OURS});
                continue;
            }

            const bool starts_first = held.order == PoseOrder::EACH || held.order == PoseOrder::FIRST;
            const bool ends_first = held.order == PoseOrder::BACK || held.order == PoseOrder::FIRST;
            CHECK(shown(sprites, id, 0) == (starts_first ? first : second));
            CHECK(shown(sprites, id, 1) == (ends_first ? first : second));
        }
    }

    CHECK(sprites.kind(wh::ids::LAST_HELD_SPRITE) == SpriteKind::STATIC);
    CHECK(sprites.find_static(wh::ids::LAST_HELD_SPRITE + 1U) == nullptr);
    CHECK(sprites.find_static(wh::renderer::SPRITE_ID_LIMIT) == nullptr);
}

TEST_CASE("the held poses go in once", "[held poses]") {
    PaletteRegistry bank(1, 105);
    SpriteSet sprites = game_poses(bank);
    REQUIRE(load_held_poses(test_archive(strips()), bank, sprites).value());
    const auto again = load_held_poses(test_archive(strips()), bank, sprites);
    REQUIRE_FALSE(again.has_value());
    CHECK(again.error().id == wh::ids::FIRST_HELD_SPRITE);
}

TEST_CASE("without a pose or a strip the worms hold what the game drew", "[held poses]") {
    PaletteRegistry bank(1, 105);
    const auto none_loaded = [&bank](SpriteSet sprites, const std::vector<StoredRecord>& stored) {
        CHECK(load_held_poses(test_archive(stored), bank, sprites) == false);
        for (std::uint32_t id = wh::ids::FIRST_HELD_SPRITE; id <= wh::ids::LAST_HELD_SPRITE; ++id) {
            CHECK(sprites.kind(id) == SpriteKind::NONE);
        }
    };
    none_loaded(game_poses(bank, Sprite::WVASLNK), strips());
    none_loaded(game_poses(bank, Sprite::WTHRHGR), strips());
    // Nor from a pose of no frames.
    SpriteSet no_frames = game_poses(bank, Sprite::WGRNLNK);
    add(no_frames, bank, std::to_underlying(Sprite::WGRNLNK), {});
    none_loaded(std::move(no_frames), strips());
    none_loaded(game_poses(bank, Sprite::WTHROW), strips());
    none_loaded(game_poses(bank, Sprite::WGRNLNK), strips());
    none_loaded(game_poses(bank, Sprite::WFLM), strips());
    none_loaded(game_poses(bank), {});

    // No strip for the aim, and a strip of another length.
    auto no_aim = strips();
    std::erase_if(no_aim, [](const StoredRecord& strip) { return strip.name == "held\\boomerang-aim.spr"; });
    none_loaded(game_poses(bank), no_aim);
    auto short_strip = strips();
    short_strip.front().record = sprite_record(WIDTH, 1, {frame({0, OURS, 0, 0})});
    none_loaded(game_poses(bank), short_strip);
    auto high_strip = strips();
    high_strip.front().record = sprite_record(WIDTH, 2, {frame({0, 0, 0, 0}), frame({0, OURS, 0, 0})});
    none_loaded(game_poses(bank), high_strip);
}

TEST_CASE("without what an overlay is made of the worms hold what the game drew", "[held poses]") {
    PaletteRegistry bank(1, 105);
    const auto loads = [&bank](SpriteSet sprites, const std::vector<StoredRecord>& stored) {
        const bool loaded = load_held_poses(test_archive(stored), bank, sprites).value();
        CHECK((sprites.kind(wh::ids::FIRST_HELD_SPRITE) == SpriteKind::STATIC) == loaded);
        return loaded;
    };
    CHECK(loads(game_poses(bank), strips()));
    // The pose it stands in for, the one it goes over, and one of no frames.
    CHECK_FALSE(loads(game_poses(bank, Sprite::WBAZ), strips()));
    CHECK_FALSE(loads(game_poses(bank, Sprite::WHANDG), strips()));
    SpriteSet no_frames = game_poses(bank, Sprite::WHGNLNK);
    add(no_frames, bank, std::to_underlying(Sprite::WHGNLNK), {});
    const bool without_frames = loads(std::move(no_frames), strips());
    CHECK_FALSE(without_frames);

    // No strip; one of another length, narrower or higher than the worm.
    auto missing = strips();
    missing.pop_back();
    CHECK_FALSE(loads(game_poses(bank), missing));
    const auto with_gun = [](std::vector<std::uint8_t> record) {
        auto stored = strips();
        strip_of(stored, "teleport-gun-draw").record = std::move(record);
        return stored;
    };
    CHECK_FALSE(loads(game_poses(bank), with_gun(sprite_record(WIDTH + 2, 1, {wide_frame()}))));
    CHECK_FALSE(loads(game_poses(bank), with_gun(sprite_record(2, 1, {frame({0, OURS}), frame({0, OURS})}))));
    CHECK_FALSE(loads(game_poses(bank), with_gun(sprite_record(WIDTH + 2, 2, {wide_frame(), wide_frame()}))));
}

TEST_CASE("a held strip that doesn't read stops the loading with its pose and why", "[held poses]") {
    PaletteRegistry bank(1, 105);
    SpriteSet sprites = game_poses(bank);
    const std::uint16_t boomerang = HELD_POSES.front().first;

    SECTION("a record past the file") {
        auto stored = strips();
        stored.front().extra_size = 0x100000;
        const auto loaded = load_held_poses(test_archive(stored), bank, sprites);
        REQUIRE_FALSE(loaded.has_value());
        CHECK(loaded.error().id == boomerang);
        CHECK(std::holds_alternative<wh::assets::RecordError>(loaded.error().error));
    }

    SECTION("a record that is not a sprite") {
        auto stored = strips();
        stored[DRAWN.size()].record = {1, 2, 3};
        const auto loaded = load_held_poses(test_archive(stored), bank, sprites);
        REQUIRE_FALSE(loaded.has_value());
        CHECK(loaded.error().id == boomerang + HELD_STANCES);
        CHECK(std::holds_alternative<wh::assets::SpriteError>(loaded.error().error));
    }

    SECTION("an overlay's that is not a sprite") {
        auto stored = strips();
        strip_of(stored, "teleport-gun-aim").record = {1, 2, 3};
        const auto loaded = load_held_poses(test_archive(stored), bank, sprites);
        REQUIRE_FALSE(loaded.has_value());
        CHECK(loaded.error().id == wh::ids::overlay_sprite(1));
        CHECK(std::holds_alternative<wh::assets::SpriteError>(loaded.error().error));
    }

    SECTION("an id already taken") {
        REQUIRE(load_held_poses(test_archive(strips()), bank, sprites) == true);
        const auto loaded = load_held_poses(test_archive(strips()), bank, sprites);
        REQUIRE_FALSE(loaded.has_value());
        CHECK(loaded.error().id == boomerang);
        CHECK(std::get<wh::renderer::SpriteSetError>(loaded.error().error) ==
              wh::renderer::SpriteSetError::ALREADY_REGISTERED);
    }
}
