// SPDX-License-Identifier: GPL-3.0-or-later
// wh::renderer::match_view's projectiles: the shot's sprite by its spin mode,
// walkers and burrowers, the fuse over it, and the pointer when it leaves the
// map.
#include <weapons/bt_shot_draw.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/renderer/match_view/weapons/projectile_draw.hh>
#include <wh/sim/state/bt_shot_poses.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

using wh::math::Fixed;
using wh::renderer::ImageId;
using wh::renderer::SortKey;
using wh::renderer::WorldImage;
using wh::renderer::WorldSprite;
using wh::renderer::match_view::ProjectileDrawError;
using wh::renderer::match_view::ProjectileLook;
using wh::renderer::match_view::ProjectileScene;
using wh::renderer::match_view::ProjectileText;
using wh::renderer::match_view::ShotSpin;
using wh::renderer::match_view::TextImageError;
using wh::renderer::match_view::TextRequest;
using wh::renderer::match_view::TextResult;

namespace {

namespace sim = wh::sim;

constexpr Fixed px(std::int32_t value) { return Fixed::from_int(value); }

class FakePictures final : public wh::renderer::match_view::ProjectilePictures {
public:
    std::expected<TextResult, TextImageError> render(ProjectileText text, const TextRequest& request) override {
        drawn.push_back({text, std::string(request.text), request.slot, request.border});

        if (fail) {
            return std::unexpected(*fail);
        }

        return TextResult{.image = ImageId{text == ProjectileText::FUSE ? 1U : 2U},
                          .width = static_cast<std::int32_t>(request.text.size()) * 4,
                          .height = 10};
    }

    struct Drawn {
        ProjectileText text;
        std::string string;
        std::int32_t slot;
        std::int32_t border;
    };

    std::vector<Drawn> drawn;
    std::optional<TextImageError> fail;
};

// A bazooka shell flying right and up.
ProjectileScene shell() {
    return {.x = px(100),
            .y = px(200),
            .speed_x = px(4),
            .speed_y = px(-4),
            .handle = 3,
            .direction = 1,
            .look = {.sprite = 50, .spin = ShotSpin::HEADING},
            .homing_look = {.sprite = 60, .spin = ShotSpin::ENTITY},
            .flight = sim::Flight::BALLISTIC,
            .fuse_ms = 3000,
            .fuse_shown_ms = 0,
            .water_level = 1000,
            .background = 5,
            .border = 6,
            .highlight = 8};
}

const WorldSprite& sprite_at(const wh::renderer::DrawList& list, std::size_t index) {
    return std::get<WorldSprite>(list.records()[index]);
}

std::int32_t phase_of(ProjectileScene shot, ProjectileLook& look) {
    FakePictures pictures;
    wh::renderer::DrawList list;
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    return list.records().empty() ? -1 : std::get<WorldSprite>(list.records().back()).phase;
}

}  // namespace

TEST_CASE("a shell is drawn turned toward where it flies", "[weapons][projectile]") {
    ProjectileLook look;
    FakePictures pictures;
    wh::renderer::DrawList list;
    REQUIRE(wh::renderer::match_view::draw_projectile(shell(), look, pictures, list).has_value());
    REQUIRE(list.records().size() == 1);
    CHECK(sprite_at(list, 0) ==
          WorldSprite{.key = SortKey{0x50007}, .x = px(100), .y = px(200), .sprite = 50, .phase = 0x2000});
    CHECK(look.phase == 0x2000);
    // Stopped, it keeps the way it last flew.
    ProjectileScene stopped = shell();
    stopped.speed_x = px(0);
    stopped.speed_y = px(0);
    CHECK(phase_of(stopped, look) == 0x2000);
    stopped.direction = -1;
    list.clear();
    REQUIRE(wh::renderer::match_view::draw_projectile(stopped, look, pictures, list).has_value());
    CHECK(sprite_at(list, 0).sprite == (0x40000 | 50));
}

TEST_CASE("a shot spins by its fuse, its own angle or its roll", "[weapons][projectile]") {
    ProjectileLook look;
    ProjectileScene shot = shell();
    shot.look.spin = ShotSpin::FUSE;
    shot.fuse_left_ms = 1500;
    CHECK(phase_of(shot, look) == 0x8000);
    shot.fuse_left_ms = 0;
    CHECK(phase_of(shot, look) == 0xFFFF);
    shot.fuse_left_ms = 4000;
    CHECK(phase_of(shot, look) == 0);
    shot.fuse_ms = 0;
    FakePictures pictures;
    wh::renderer::DrawList list;
    CHECK(wh::renderer::match_view::draw_projectile(shot, look, pictures, list) ==
          std::unexpected(ProjectileDrawError::FUSE_DIVIDE_FAULT));

    shot = shell();
    shot.homing_started = true;  // the second look: the entity's angle
    shot.angle = 0x1000;
    shot.spin = 0x2000;
    shot.between_frames = 0x8000;
    CHECK(phase_of(shot, look) == 0x1000);
    shot.targetable = true;
    CHECK(phase_of(shot, look) == 0x2000);
    shot.settle_hold = true;
    CHECK(phase_of(shot, look) == 0x1000);

    shot = shell();
    shot.look.spin = ShotSpin::ROLL;
    shot.speed_x = px(-5);
    list.clear();
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    CHECK(sprite_at(list, 0).sprite == (0x40000 | 52));  // 2.5 rounds to 2, mirrored by its run
    shot.speed_x = px(20);
    shot.direction = -1;
    list.clear();
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    CHECK(sprite_at(list, 0).sprite == 53);
    shot.look.spin = static_cast<ShotSpin>(7);
    list.clear();
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    CHECK(sprite_at(list, 0).sprite == (0x40000 | 50));
}

TEST_CASE("an alternate or drowned shot changes its sprite", "[weapons][projectile]") {
    ProjectileLook look;
    FakePictures pictures;
    wh::renderer::DrawList list;
    ProjectileScene shot = shell();
    shot.alternate = true;
    shot.alternate_sprite = 47;
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    CHECK(sprite_at(list, 0).sprite == 47);
    shot.halve_impulse = true;
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    CHECK(sprite_at(list, 1) ==
          WorldSprite{.key = SortKey{0x50007}, .x = px(100), .y = px(200), .sprite = 0x284, .phase = 0});
    shot.halve_impulse = false;
    shot.drowned = true;
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    CHECK(sprite_at(list, 2).sprite == 0x284);
}

TEST_CASE("the fuse is shown under its threshold or with the precise readouts", "[weapons][projectile]") {
    ProjectileLook look;
    FakePictures pictures;
    wh::renderer::DrawList list;
    ProjectileScene shot = shell();
    shot.fuse_left_ms = 3500;
    shot.fuse_shown_ms = 5000;
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    REQUIRE(list.records().size() == 2);
    CHECK(std::get<WorldImage>(list.records()[0]) == WorldImage{.key = SortKey{0x50006},
                                                                .x = px(82),
                                                                .y = px(182),
                                                                .image = ImageId{1},
                                                                .source_right = 4,
                                                                .source_bottom = 10,
                                                                .blit_flags = 0});
    CHECK(pictures.drawn[0].string == "4");
    CHECK(pictures.drawn[0].slot == 6);
    shot.fuse_left_ms = 2001;
    shot.frame_count = 25;
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    CHECK(pictures.drawn[1].slot == 0);
    CHECK(pictures.drawn[1].border == 8);
    shot.frame_count = 0;
    shot.fuse_labels = true;
    shot.fuse_shown_ms = 0;
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    CHECK(pictures.drawn[2].string == "2.00");
    CHECK(pictures.drawn[2].border == 6);
    shot.fuse_labels = false;
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    shot.fuse_labels = true;
    shot.drowned = true;
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    CHECK(pictures.drawn.size() == 3);
    shot.drowned = false;
    pictures.fail = TextImageError::NO_FONT;
    CHECK(wh::renderer::match_view::draw_projectile(shot, look, pictures, list) ==
          std::unexpected(ProjectileDrawError::TEXT_NO_FONT));
    pictures.fail = TextImageError::FONT_SLOT_OUT_OF_TABLE;
    CHECK(wh::renderer::match_view::draw_projectile(shot, look, pictures, list) ==
          std::unexpected(ProjectileDrawError::TEXT_FONT_OUT_OF_TABLE));

    CHECK(wh::renderer::match_view::projectile_fuse_text(1234, true) == "1.23");
    CHECK(wh::renderer::match_view::projectile_fuse_text(1234, false) == "2");
    CHECK(wh::renderer::match_view::projectile_fuse_text(-1234, true) == "-1.-23");
}

TEST_CASE("a walker walks, rests lifted and drowns", "[weapons][projectile]") {
    ProjectileLook look;
    FakePictures pictures;
    wh::renderer::DrawList list;
    ProjectileScene sheep = shell();
    sheep.flight = sim::Flight::WALKING;
    sheep.walk_phase = sim::WalkPhase::FLYING;
    sheep.heading = 0x1234;
    sheep.walk_sprites = {70, 71};
    sheep.frame = 5;
    REQUIRE(wh::renderer::match_view::draw_projectile(sheep, look, pictures, list).has_value());
    CHECK(sprite_at(list, 0) ==
          WorldSprite{.key = SortKey{0x50007}, .x = px(100), .y = px(200), .sprite = 70, .phase = 0x1234});
    CHECK(look.phase == 0x1234);
    sheep.frame = 10;
    REQUIRE(wh::renderer::match_view::draw_projectile(sheep, look, pictures, list).has_value());
    CHECK(sprite_at(list, 1).sprite == 71);
    sheep.water_level = 200;  // at the water: underwater
    sheep.walk_sprites = {14, 15};
    REQUIRE(wh::renderer::match_view::draw_projectile(sheep, look, pictures, list).has_value());
    CHECK(sprite_at(list, 2).sprite == 0x275);

    sheep.water_level = 1000;
    sheep.walk_phase = sim::WalkPhase::LANDED;
    sheep.walk_lift = -3;
    REQUIRE(wh::renderer::match_view::draw_projectile(sheep, look, pictures, list).has_value());
    CHECK(sprite_at(list, 3).y == px(197));

    sheep.drowned = true;
    sheep.frame = 25;
    sheep.direction = -1;
    sheep.look.sprite = 45;
    REQUIRE(wh::renderer::match_view::draw_projectile(sheep, look, pictures, list).has_value());
    CHECK(sprite_at(list, 4) ==
          WorldSprite{.key = SortKey{0x50007}, .x = px(100), .y = px(200), .sprite = 0x40283, .phase = 0x8000});
    sheep.direction = 1;
    REQUIRE(wh::renderer::match_view::draw_projectile(sheep, look, pictures, list).has_value());
    CHECK(sprite_at(list, 5).sprite == 0x283);
}

TEST_CASE("a burrower digs through its sprites, turned to its run", "[weapons][projectile]") {
    ProjectileLook look;
    FakePictures pictures;
    wh::renderer::DrawList list;
    ProjectileScene mole = shell();
    mole.flight = sim::Flight::BURROWING;
    mole.dig_sprites = {80, 81, 82, 83};
    mole.speed_x = px(-4);
    mole.speed_y = px(0);
    REQUIRE(wh::renderer::match_view::draw_projectile(mole, look, pictures, list).has_value());
    CHECK(sprite_at(list, 0).sprite == 80);
    CHECK(sprite_at(list, 0).phase == 0x8000);  // twice a quarter turn
    CHECK(look.phase == 0x8000);
    mole.digging = true;

    for (const auto& [frame, sprite] : {std::pair{0U, 81U}, std::pair{3U, 82U}, std::pair{6U, 83U}}) {
        mole.frame = frame;
        list.clear();
        REQUIRE(wh::renderer::match_view::draw_projectile(mole, look, pictures, list).has_value());
        CHECK(sprite_at(list, 0).sprite == sprite);
    }

    mole.frame = static_cast<std::uint32_t>(-3);  // a negative count keeps its sprite
    list.clear();
    REQUIRE(wh::renderer::match_view::draw_projectile(mole, look, pictures, list).has_value());
    CHECK(sprite_at(list, 0).sprite == 50);
    mole.speed_y = px(4);
    mole.speed_x = px(0);
    list.clear();
    REQUIRE(wh::renderer::match_view::draw_projectile(mole, look, pictures, list).has_value());
    CHECK(sprite_at(list, 0).phase == 0xFFFF);  // twice a half turn, held at full
    CHECK(look.phase == 0x10000);
}

TEST_CASE("a shot off the map is pointed at from 48 pixels in", "[weapons][projectile]") {
    wh::renderer::match_view::ProjectilePointerScene shot{.x = px(500),
                                                          .y = px(-100),
                                                          .speed_x = px(0),
                                                          .speed_y = px(-3),
                                                          .handle = 2,
                                                          .team = 1,
                                                          .team_marker = 4,
                                                          .map_left = px(0),
                                                          .map_right = px(1000),
                                                          .map_top = px(0),
                                                          .logic_version = 200,
                                                          .background = 5,
                                                          .border = 6};
    FakePictures pictures;
    wh::renderer::DrawList list;
    REQUIRE(wh::renderer::match_view::draw_projectile_pointer(shot, pictures, list).has_value());
    REQUIRE(list.records().size() == 2);
    // Up: atan2(0, 3) = 0, faced back half a turn.
    CHECK(sprite_at(list, 0) ==
          WorldSprite{.key = SortKey{0x50009}, .x = px(500), .y = px(48), .sprite = 36, .phase = 0x8000});
    CHECK(pictures.drawn[0].string == "14");
    CHECK(std::get<WorldImage>(list.records()[1]) == WorldImage{.key = SortKey{0xD0008},
                                                                .x = px(500),
                                                                .y = px(80),
                                                                .image = ImageId{2},
                                                                .source_right = 8,
                                                                .source_bottom = 10,
                                                                .blit_flags = 0});
    shot.team = 0;
    shot.x = px(-200);
    shot.y = px(100);
    shot.speed_y = px(0);  // still: no way back
    list.clear();
    REQUIRE(wh::renderer::match_view::draw_projectile_pointer(shot, pictures, list).has_value());
    REQUIRE(list.records().size() == 1);
    CHECK(std::get<WorldImage>(list.records()[0]).x == px(48));
    shot.x = px(1200);
    shot.speed_x = px(2);  // flying right, its marker faces back left
    list.clear();
    REQUIRE(wh::renderer::match_view::draw_projectile_pointer(shot, pictures, list).has_value());
    CHECK(std::get<WorldImage>(list.records()[0]).x == px(920));
    shot.x = px(500);
    list.clear();
    REQUIRE(wh::renderer::match_view::draw_projectile_pointer(shot, pictures, list).has_value());
    CHECK(list.records().empty());
    shot.y = px(-1);
    pictures.fail = TextImageError::NO_FONT;
    CHECK(wh::renderer::match_view::draw_projectile_pointer(shot, pictures, list) ==
          std::unexpected(ProjectileDrawError::TEXT_NO_FONT));
}

namespace {

// The sprite and phase a Bait & Tackle shot is drawn with.
WorldSprite bt_drawn(const ProjectileScene& shot) {
    ProjectileLook look;
    FakePictures pictures;
    wh::renderer::DrawList list;
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    REQUIRE_FALSE(list.records().empty());
    return std::get<WorldSprite>(list.records().back());
}

// Every sprite it is drawn with, in order.
std::vector<WorldSprite> sprites_of(const ProjectileScene& shot) {
    ProjectileLook look;
    FakePictures pictures;
    wh::renderer::DrawList list;
    REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
    std::vector<WorldSprite> sprites;
    for (const auto& record : list.records()) {
        sprites.push_back(std::get<WorldSprite>(record));
    }

    return sprites;
}

std::uint32_t bt_sprite(wh::ids::BtSprite sprite) { return std::to_underlying(sprite); }

constexpr std::uint32_t MIRRORED = 0x40000;

}  // namespace

TEST_CASE("Bait & Tackle's own shots loop through their own frames as time passes", "[weapons][projectile][bt art]") {
    ProjectileScene shot = shell();
    shot.frame = 8;

    SECTION("the Sticky Grenade flies as it spins, and stuck to land its goo wobbles") {
        shot.flight = sim::Flight::STICKY;
        shot.look = {.sprite = std::to_underlying(wh::ids::BtSprite::STICKY), .spin = ShotSpin::HEADING};
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::STICKY));
        shot.settle_hold = true;
        CHECK(bt_drawn(shot) == WorldSprite{.key = SortKey{0x50007},
                                            .x = px(100),
                                            .y = px(200),
                                            .sprite = bt_sprite(wh::ids::BtSprite::STICKY_STUCK),
                                            .phase = 0x4000});
        // Under water it draws as its shot would.
        shot.drowned = true;
        CHECK(bt_drawn(shot).sprite != bt_sprite(wh::ids::BtSprite::STICKY_STUCK));
    }

    SECTION("the Black Hole's open vortex turns") {
        shot.flight = sim::Flight::BLACK_HOLE_OPEN;
        shot.frame = 12;
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::VORTEX));
        CHECK(bt_drawn(shot).phase == 0x4000);
    }

    SECTION("the Sentry Gun falls, stands guard facing its gun, fires and breaks") {
        shot.flight = sim::Flight::SENTRY;
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::SENTRY));
        shot.speed_x = px(-1);
        CHECK(bt_drawn(shot).sprite == (bt_sprite(wh::ids::BtSprite::SENTRY) | MIRRORED));
        CHECK(bt_drawn(shot).phase == 0);

        shot.flight = sim::Flight::SENTRY_ARMED;
        shot.frame = 16;
        shot.heading = 0x1000;
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::SENTRY));
        CHECK(bt_drawn(shot).phase == 0x4000);
        shot.heading = 0x8000;
        CHECK(bt_drawn(shot).sprite == (bt_sprite(wh::ids::BtSprite::SENTRY) | MIRRORED));
        shot.heading = 0xF000;
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::SENTRY));
        shot.frame = 3;
        shot.sentry_firing = true;
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::SENTRY_FIRE));
        CHECK(bt_drawn(shot).phase == 0x4000);
        shot.sentry_mode = sim::SentryMode::SWITCHED_OFF;
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::SENTRY_BROKEN));
        CHECK(bt_drawn(shot).phase == 0);
    }

    SECTION("an open Black Hole and a set Sentry Gun show no fuse, where they keep their health") {
        shot.fuse_labels = true;
        shot.fuse_left_ms = 50;
        const auto labels = [](const ProjectileScene& drawn) {
            ProjectileLook look;
            FakePictures pictures;
            wh::renderer::DrawList list;
            REQUIRE(wh::renderer::match_view::draw_projectile(drawn, look, pictures, list).has_value());
            return std::ranges::count_if(list.records(),
                                         [](const auto& record) { return std::holds_alternative<WorldImage>(record); });
        };
        shot.flight = sim::Flight::STICKY;
        CHECK(labels(shot) == 1);
        shot.flight = sim::Flight::BLACK_HOLE_OPEN;
        CHECK(labels(shot) == 0);
        shot.flight = sim::Flight::SENTRY_ARMED;
        CHECK(labels(shot) == 0);
        shot.flight = sim::Flight::TOTEM_STANDING;
        CHECK(labels(shot) == 0);
    }

    SECTION("the Buffalo of Lies charges its way; another walker walks as WA's") {
        shot.flight = sim::Flight::WALKING;
        shot.look = {.sprite = std::to_underlying(wh::ids::BtSprite::BUFFALO), .spin = ShotSpin::ROLL};
        shot.frame = 6;
        shot.direction = -1;
        CHECK(bt_drawn(shot).sprite == (bt_sprite(wh::ids::BtSprite::BUFFALO) | MIRRORED));
        CHECK(bt_drawn(shot).phase == 0x4000);
        shot.direction = 1;
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::BUFFALO));
        shot.look.sprite = 153;
        CHECK(bt_drawn(shot).sprite != bt_sprite(wh::ids::BtSprite::BUFFALO));
    }

    SECTION("a Ferret runs its way, falling or not") {
        shot.flight = sim::Flight::WALKING;
        shot.look = {.sprite = std::to_underlying(wh::ids::BtSprite::FERRET), .spin = ShotSpin::ROLL};
        shot.walk_phase = sim::WalkPhase::FLYING;
        shot.frame = 5;
        shot.direction = -1;
        CHECK(bt_drawn(shot).sprite == (bt_sprite(wh::ids::BtSprite::FERRET) | MIRRORED));
        CHECK(bt_drawn(shot).phase == 0x4000);
        shot.direction = 1;
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::FERRET));
    }

    SECTION("a Bunker Buster turns its drill as it falls and drills, and is gone once its blasts go off") {
        shot.look = {.sprite = std::to_underlying(wh::ids::BtSprite::SUPER_BUNKER_BUSTER), .spin = ShotSpin::HEADING};
        shot.frame = 2;
        for (const sim::Flight flight : {sim::Flight::BUNKER_BUSTER, sim::Flight::BUNKER_DRILLING}) {
            shot.flight = flight;
            CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::SUPER_BUNKER_BUSTER));
            CHECK(bt_drawn(shot).phase == 0x4000);
        }

        shot.flight = sim::Flight::BUNKER_BLASTS;
        CHECK(sprites_of(shot).empty());
    }

    SECTION("a Termite falls its way and gnaws as it digs") {
        shot.look = {.sprite = std::to_underlying(wh::ids::BtSprite::TERMITE), .spin = ShotSpin::HEADING};
        shot.flight = sim::Flight::TERMITE;
        shot.speed_x = px(-1);
        CHECK(bt_drawn(shot).sprite == (bt_sprite(wh::ids::BtSprite::TERMITE) | MIRRORED));
        shot.speed_x = px(1);
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::TERMITE));
        shot.flight = sim::Flight::TERMITE_DIGGING;
        shot.frame = 9;
        shot.direction = -1;
        CHECK(bt_drawn(shot).sprite == (bt_sprite(wh::ids::BtSprite::TERMITE) | MIRRORED));
        CHECK(bt_drawn(shot).phase == 0x8000);
        shot.direction = 1;
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::TERMITE));
    }

    SECTION("what stands for turns runs through its frames") {
        struct Standing {
            sim::Flight flight;
            wh::ids::BtSprite sprite;
            std::uint32_t loop;  // 0 for one that keeps still
        };

        for (const Standing& standing :
             {Standing{sim::Flight::TOTEM, wh::ids::BtSprite::TOTEM, 60},
              Standing{sim::Flight::TOTEM_STANDING, wh::ids::BtSprite::TOTEM, 60},
              Standing{sim::Flight::MAGNET, wh::ids::BtSprite::MAGNET_ATTRACT, 0},
              Standing{sim::Flight::BATTERY_LIVE, wh::ids::BtSprite::PHONE_BATTERY_LIVE, 12},
              Standing{sim::Flight::PRESENT_WAITING, wh::ids::BtSprite::PRESENT_TICKING, 50}}) {
            CAPTURE(standing.flight);
            shot.flight = standing.flight;
            shot.frame = standing.loop + (standing.loop / 2);
            CHECK(bt_drawn(shot).sprite == bt_sprite(standing.sprite));
            CHECK(bt_drawn(shot).phase == (standing.loop == 0 ? 0 : 0x8000));
        }

        // An Electromagnet shows whether it draws or pushes.
        shot.flight = sim::Flight::MAGNET_STANDING;
        shot.frame = 45;
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::MAGNET_ATTRACT));
        CHECK(bt_drawn(shot).phase == 0x8000);
        shot.direction = -1;
        CHECK(bt_drawn(shot).sprite == bt_sprite(wh::ids::BtSprite::MAGNET_REPEL));
    }

    SECTION("a phone battery's shock is a row of sparks from worm to worm") {
        shot.flight = sim::Flight::BATTERY_LIVE;
        shot.shocking = true;
        shot.shock_from_x = px(100);
        shot.shock_from_y = px(200);
        for (const auto& [across, down] : {std::pair{60, 20}, std::pair{20, -60}}) {
            CAPTURE(across, down);
            shot.shock_to_x = px(100 + across);
            shot.shock_to_y = px(200 + down);
            const std::vector<WorldSprite> sparks = sprites_of(shot);
            // One every ten pixels, both ends too, and the battery over them.
            REQUIRE(sparks.size() == 8);
            for (std::size_t piece = 0; piece < 7; ++piece) {
                CHECK(sparks[piece].sprite == bt_sprite(wh::ids::BtSprite::SPARK));
                // They wander to the sides of the way they go.
                const std::int32_t step = static_cast<std::int32_t>(piece);
                const std::int32_t off_x = sparks[piece].x.whole() - (100 + (across * step / 6));
                const std::int32_t off_y = sparks[piece].y.whole() - (200 + (down * step / 6));
                CHECK((across > down * -1 ? off_x : off_y) == 0);
                CHECK(std::abs(off_x + off_y) <= 5);
            }

            CHECK(sparks.back().sprite == bt_sprite(wh::ids::BtSprite::PHONE_BATTERY_LIVE));
        }
    }

    SECTION("a bolt of lightning stands from past the sky's top down to its point") {
        shot.flight = sim::Flight::LIGHTNING;
        shot.x = px(0);
        shot.y = px(0);
        shot.target_x = px(300);
        shot.target_y = px(100);
        shot.frame = 0;
        const std::vector<WorldSprite> bolt = sprites_of(shot);
        // 356 pixels, 64 a piece.
        REQUIRE(bolt.size() == 6);
        CHECK(bolt.front().y == px(68));
        for (const WorldSprite& piece : bolt) {
            CHECK(piece.sprite == bt_sprite(wh::ids::BtSprite::LIGHTNING_BOLT));
            CHECK(piece.x == px(300));
        }
    }

    SECTION("a mark and a thief's hand are nowhere themselves") {
        for (const sim::Flight flight : {sim::Flight::MARK, sim::Flight::STEAL}) {
            shot.flight = flight;
            CHECK(sprites_of(shot).empty());
        }
    }
}

TEST_CASE("the OMG Strike's satellite comes in, charges, fires a slanted cone and goes",
          "[weapons][projectile][bt art]") {
    using wh::ids::BtSprite;
    using wh::renderer::FillArea;
    ProjectileScene shot = shell();
    shot.flight = sim::Flight::LASER;
    shot.x = px(300);
    shot.y = px(-100);
    shot.beam_core = 1;
    shot.beam_pale = 2;
    shot.beam_edge = 3;
    shot.bt.age = 0;
    CHECK(sprites_of(shot).empty());

    shot.bt.age = 1;
    const WorldSprite coming = bt_drawn(shot);
    CHECK(coming.sprite == bt_sprite(BtSprite::SATELLITE));
    CHECK(coming.x < px(300));
    CHECK(coming.y < px(-100));
    shot.bt.age = sim::LASER_ARRIVED;
    CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::SATELLITE_CHARGE));
    CHECK(bt_drawn(shot).x == px(300));
    CHECK(bt_drawn(shot).phase == 0);
    CHECK(sprites_of(shot).size() == 1);

    // The beam is wide open halfway through, and leans the way it was called.
    shot.bt.age = (sim::LASER_CHARGED + sim::LASER_FIRED) / 2;
    for (const std::int32_t way : {-1, 1}) {
        CAPTURE(way);
        shot.direction = way;
        ProjectileLook look;
        FakePictures pictures;
        wh::renderer::DrawList list;
        REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
        Fixed left = px(30000);
        Fixed right = px(-30000);
        Fixed lowest = px(-30000);
        std::array<bool, 4> colours{};
        for (const auto& record : list.records()) {
            if (const auto* const line = std::get_if<FillArea>(&record); line != nullptr) {
                left = std::min(left, line->left);
                right = std::max(right, line->right);
                lowest = std::max(lowest, line->bottom);
                colours.at(static_cast<std::size_t>(line->colour)) = true;
                CHECK(line->left <= line->right);
            }
        }

        CHECK(colours == std::array<bool, 4>{false, true, true, true});
        // It goes on below the water.
        CHECK(lowest > px(1000));
        const std::int32_t below = lowest.whole() + 100;
        const std::int32_t far = sim::laser_across(sim::LASER_FAR_SLOPE, below);
        const std::int32_t reached = way > 0 ? right.whole() - 300 : 300 - left.whole();
        CHECK(std::abs(reached - far) <= 4);
        CHECK((way > 0 ? left >= px(299) : right <= px(301)));
    }

    // Fired, it is a satellite again, on its way out.
    shot.direction = 1;
    shot.bt.age = sim::LASER_FIRED + 10;
    CHECK(sprites_of(shot).size() == 1);
    CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::SATELLITE));
    CHECK(bt_drawn(shot).x > px(300));
}

TEST_CASE("each of Bait & Tackle's shots that stands or flies in its own way has its own picture",
          "[weapons][projectile][bt art]") {
    using wh::ids::BtSprite;

    struct Shown {
        sim::Flight flight{};
        BtSprite sprite{};
        // The frames of its loop, or 0 for one that keeps still.
        std::uint32_t loop = 0;
        bool turns = false;  // whether it is mirrored facing the other way
    };

    constexpr std::array SHOTS{
        Shown{.flight = sim::Flight::COW, .sprite = BtSprite::DIVE_COW, .loop = 12},
        Shown{.flight = sim::Flight::TELEPORT_BOLT, .sprite = BtSprite::TELEPORT_BOLT, .loop = 8},
        Shown{.flight = sim::Flight::CHARM, .sprite = BtSprite::CHARM_GOOD, .loop = 0},
        Shown{.flight = sim::Flight::CHARM_STANDING, .sprite = BtSprite::CHARM_GOOD, .loop = 48},
        Shown{.flight = sim::Flight::FLARE, .sprite = BtSprite::FLARE_SPIN, .loop = 32},
        Shown{.flight = sim::Flight::FLARE_BURNING, .sprite = BtSprite::FLARE, .loop = 16},
        Shown{.flight = sim::Flight::VOODOO, .sprite = BtSprite::VOODOO_DOLL, .loop = 48},
        Shown{.flight = sim::Flight::VOODOO_STANDING, .sprite = BtSprite::VOODOO_DOLL, .loop = 48},
        Shown{.flight = sim::Flight::COMET, .sprite = BtSprite::COMET, .loop = 12, .turns = true},
        Shown{.flight = sim::Flight::DRONE, .sprite = BtSprite::DRONE, .loop = 8, .turns = true},
        Shown{.flight = sim::Flight::DRONE_FALLING, .sprite = BtSprite::DRONE_FALLING, .loop = 24, .turns = true},
        Shown{.flight = sim::Flight::ROPE_SHEEP, .sprite = BtSprite::ROPE_SHEEP, .loop = 24, .turns = true},
    };
    for (const Shown& shown : SHOTS) {
        CAPTURE(shown.flight);
        ProjectileScene shot = shell();
        shot.flight = shown.flight;
        shot.frame = shown.loop + (shown.loop / 4);
        const WorldSprite drawn = bt_drawn(shot);
        CHECK(drawn.sprite == bt_sprite(shown.sprite));
        CHECK(drawn.phase == (shown.loop == 0 ? 0 : 0x4000));
        CHECK(drawn.x == px(100));
        CHECK(drawn.y == px(200));
        if (shown.turns) {
            shot.direction = -1;
            CHECK(bt_drawn(shot).sprite == (bt_sprite(shown.sprite) | MIRRORED));
        }

        // Sinking it is drawn as any other shot is.
        shot.drowned = true;
        ProjectileScene plain = shell();
        plain.direction = shot.direction;
        plain.drowned = true;
        plain.frame = shot.frame;
        CHECK(bt_drawn(shot) == bt_drawn(plain));
    }

    ProjectileScene shot = shell();
    SECTION("a cow faces where it glides") {
        shot.flight = sim::Flight::COW;
        shot.speed_x = px(-1);
        CHECK(bt_drawn(shot).sprite == (bt_sprite(BtSprite::DIVE_COW) | MIRRORED));
    }

    SECTION("a die shows the middle of its face's part of the strip") {
        shot.flight = sim::Flight::DICE_LYING;
        shot.bt.face = 1;
        CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::DICE_FACE));
        CHECK(bt_drawn(shot).phase == 0x10000 / 12);
        shot.bt.face = 6;
        CHECK(bt_drawn(shot).phase == 11 * 0x10000 / 12);
    }

    SECTION("a charm of bad luck looks it") {
        shot.flight = sim::Flight::CHARM_STANDING;
        shot.direction = -1;
        CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::CHARM_EVIL));
    }

    SECTION("a stinger points where it flies, sways in the land and strikes") {
        shot.flight = sim::Flight::STINGER;
        shot.speed_x = {};
        shot.speed_y = px(3);
        CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::STINGER_TIP));
        CHECK(bt_drawn(shot).phase == 0x8000);
        shot.flight = sim::Flight::STINGER_SET;
        shot.frame = 12;
        CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::STINGER_SET));
        CHECK(bt_drawn(shot).phase == 0x4000);
        CHECK(bt_drawn(shot).y < px(200));
        shot.bt.left = sim::STING_FRAMES;
        CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::STINGER_STRIKE));
        CHECK(bt_drawn(shot).phase == 0);
        shot.bt.left = sim::STING_FRAMES / 2;
        CHECK(bt_drawn(shot).phase == 0x8000);
    }

    SECTION("a ball of the lick glistens, and swells in its last moment") {
        shot.flight = sim::Flight::STICKY;
        shot.look.sprite = std::to_underlying(BtSprite::LICK_BALL);
        shot.fuse_left_ms = 2000;
        shot.frame = 16;
        CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::LICK_BALL));
        // The first two thirds of its strip are that.
        CHECK(bt_drawn(shot).phase < 0x10000 * 2 / 3);
        shot.fuse_left_ms = sim::BALL_SWELLS_MS / 2;
        CHECK(bt_drawn(shot).phase > 0x10000 * 2 / 3);
        shot.fuse_left_ms = 0;
        CHECK(bt_drawn(shot).phase == 0xFFFF);
    }

    SECTION("what an E.M.P. Grenade put out stands still as what it was") {
        shot.flight = sim::Flight::SWITCHED_OFF;
        shot.bt.left = std::to_underlying(sim::Flight::SENTRY_ARMED);
        CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::SENTRY_BROKEN));
        shot.bt.left = std::to_underlying(sim::Flight::MAGNET_STANDING);
        CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::MAGNET_ATTRACT));
        shot.direction = -1;
        CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::MAGNET_REPEL));
        CHECK(bt_drawn(shot).phase == 0);
    }

    SECTION("the W1 Rocket falls nose down, its flame flickering") {
        shot.look.sprite = std::to_underlying(BtSprite::W1_ROCKET);
        shot.frame = 2;
        CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::W1_ROCKET));
        CHECK(bt_drawn(shot).phase == 0x4000);
    }

    SECTION("what acts at once is nowhere itself") {
        for (const sim::Flight flight : {sim::Flight::SWAP, sim::Flight::SHIELD, sim::Flight::CRATE_DROP}) {
            shot.flight = flight;
            CHECK(sprites_of(shot).empty());
        }
    }
}

TEST_CASE("the cord between two of a chain is drawn piece by piece", "[weapons][projectile][bt art]") {
    using wh::ids::BtSprite;
    for (const bool stinger : {false, true}) {
        wh::renderer::DrawList list;
        wh::renderer::match_view::draw_cord(
            {.from_x = px(100), .from_y = px(200), .to_x = px(100), .to_y = px(160), .stinger = stinger}, list);
        REQUIRE(list.records().size() > 10);
        const auto& first = std::get<WorldSprite>(list.records().front());
        const auto& last = std::get<WorldSprite>(list.records().back());
        CHECK(first.sprite == bt_sprite(stinger ? BtSprite::STINGER_CORD : BtSprite::LICK_CORD));
        CHECK(first.y == px(200));
        CHECK(last.x == px(100));
        CHECK(last.y < px(165));
        CHECK(last.y >= px(160));
    }
}

TEST_CASE("what comes over the target is drawn there, not where its shot is", "[weapons][projectile][bt art]") {
    using wh::ids::BtSprite;
    ProjectileScene shot = shell();
    shot.target_x = px(300);
    shot.target_y = px(250);

    SECTION("Boggy B sways under his rotor over his sight, until he throws his grenade") {
        shot.flight = sim::Flight::SWINGER;
        shot.bt.sway = 25;
        const std::vector<WorldSprite> aiming = sprites_of(shot);
        REQUIRE(aiming.size() == 2);
        CHECK(aiming[0].sprite == bt_sprite(BtSprite::PARATROOPER));
        CHECK(aiming[0].x == px(325));
        CHECK(aiming[0].y == px(70));
        CHECK(aiming[1].sprite == std::to_underlying(wh::ids::Sprite::CURSORR));
        CHECK(aiming[1].x == px(325));
        CHECK(aiming[1].y == px(250));

        shot.bt.end_x = px(310);
        shot.bt.end_y = px(250);
        shot.bt.left = sim::BOGGY_FALL_FRAMES / 2;
        const std::vector<WorldSprite> thrown = sprites_of(shot);
        REQUIRE(thrown.size() == 2);
        CHECK(thrown[1].sprite == std::to_underlying(wh::ids::Sprite::GRENADE));
        CHECK(thrown[1].x == px(310));
        CHECK(thrown[1].y == px(70 + 45));  // a quarter of the way in half the time
    }

    SECTION("the monkey carries his drum over the target, lets go of it and flies on") {
        shot.flight = sim::Flight::MONKEY;
        shot.bt.end_x = px(300);
        shot.bt.end_y = px(180);
        CHECK(sprites_of(shot).empty());
        shot.bt.age = sim::MONKEY_ARRIVES_FRAMES - 25;
        const std::vector<WorldSprite> coming = sprites_of(shot);
        REQUIRE(coming.size() == 2);
        CHECK(coming[0].sprite == bt_sprite(BtSprite::WINGED_MONKEY));
        CHECK(coming[0].x == px(300 - 75 - sim::MONKEY_DRUM_BEFORE));
        CHECK(coming[0].y == px(180 - 35 - sim::MONKEY_DRUM_BELOW));
        CHECK(coming[1].sprite == std::to_underlying(wh::ids::Sprite::OILDRUM1));
        CHECK(coming[1].x == px(300 - 75));
        CHECK(coming[1].y == px(180 - 35));
        // At the target the drum is the match's.
        shot.bt.age = sim::MONKEY_ARRIVES_FRAMES;
        CHECK(sprites_of(shot).size() == 1);
        CHECK(bt_drawn(shot).x == px(300 - sim::MONKEY_DRUM_BEFORE));
        shot.bt.age += 50;
        CHECK(sprites_of(shot).size() == 1);
        CHECK(bt_drawn(shot).x == px(600 - sim::MONKEY_DRUM_BEFORE));
    }

    SECTION("the cows' plane is the strikes', facing the way it flies") {
        shot.flight = sim::Flight::COW_PLANE;
        CHECK(bt_drawn(shot).sprite == (std::to_underlying(wh::ids::Sprite::AIRJETB) | MIRRORED));
        CHECK(bt_drawn(shot).x == px(100));
        shot.direction = -1;
        CHECK(bt_drawn(shot).sprite == std::to_underlying(wh::ids::Sprite::AIRJETB));
    }

    SECTION("a W1 Rocket waits on its submarine, its turns written at the target") {
        shot.flight = sim::Flight::ROCKET_WAITING;
        shot.bt.turns = 3;
        ProjectileLook look;
        FakePictures pictures;
        wh::renderer::DrawList list;
        REQUIRE(wh::renderer::match_view::draw_projectile(shot, look, pictures, list).has_value());
        REQUIRE(list.records().size() == 2);
        REQUIRE(pictures.drawn.size() == 1);
        CHECK(pictures.drawn[0].string == "3");
        CHECK(std::get<WorldImage>(list.records()[0]).x < px(300));
        CHECK(std::get<WorldImage>(list.records()[0]).y < px(250));
        CHECK(sprite_at(list, 1).sprite == bt_sprite(BtSprite::SUBMARINE));
        CHECK(sprite_at(list, 1).x == px(300));
        CHECK(sprite_at(list, 1).y == px(994));

        pictures.fail = TextImageError::NO_FONT;
        CHECK(wh::renderer::match_view::draw_projectile(shot, look, pictures, list) ==
              std::unexpected(ProjectileDrawError::TEXT_NO_FONT));
    }
}

TEST_CASE("a beam and a shock are lines, and what shows for a moment goes once through its strip",
          "[weapons][projectile][bt art]") {
    using wh::ids::BtSprite;
    ProjectileScene shot = shell();
    shot.flight = sim::Flight::SHOWN;
    shot.target_x = px(160);
    shot.target_y = px(200);
    shot.frame = 2;
    for (const BtSprite sprite : {BtSprite::EQUALISER_BEAM, BtSprite::SPARK}) {
        CAPTURE(sprite);
        shot.look.sprite = std::to_underlying(sprite);
        const std::vector<WorldSprite> line = sprites_of(shot);
        REQUIRE(line.size() == 5);
        for (std::size_t piece = 0; piece < line.size(); ++piece) {
            CHECK(line.at(piece).sprite == bt_sprite(sprite));
            CHECK(line.at(piece).x == px(100 + (12 * static_cast<std::int32_t>(piece))));
            CHECK(line.at(piece).y == px(200));
            CHECK(line.at(piece).phase == 0x4000);
        }
    }

    shot.look.sprite = std::to_underlying(BtSprite::EMP_BLAST);
    shot.fuse_ms = sim::PULSE_FRAMES;
    shot.bt.age = sim::PULSE_FRAMES / 2;
    CHECK(sprites_of(shot).size() == 1);
    CHECK(bt_drawn(shot).sprite == bt_sprite(BtSprite::EMP_BLAST));
    CHECK(bt_drawn(shot).phase == 0x8000);
    shot.bt.age = sim::PULSE_FRAMES;
    CHECK(bt_drawn(shot).phase == (sim::PULSE_FRAMES - 1) * 0x10000 / sim::PULSE_FRAMES);
    shot.bt.age = -1;
    CHECK(sprites_of(shot).empty());
}

TEST_CASE("a Luzi's bolt is a line behind where it is, bent where it bounced", "[weapons][projectile][bt art]") {
    ProjectileScene shot = shell();
    shot.flight = sim::Flight::LUZI;
    shot.x = px(150);
    shot.y = px(200);
    // Let go here: it is no longer than its way so far.
    shot.bt.end_x = px(150);
    shot.bt.end_y = px(200);
    shot.bt.before_x = px(150);
    shot.bt.before_y = px(200);
    CHECK(sprites_of(shot).empty());
    shot.bt.end_x = px(140);
    shot.bt.before_x = px(140);
    CHECK(sprites_of(shot).size() == 2 * 10);

    // Its glow first, then its middle, each a full bolt long.
    shot.bt.end_x = px(50);
    shot.bt.before_x = px(50);
    const std::vector<WorldSprite> bolt = sprites_of(shot);
    REQUIRE(bolt.size() == 2 * static_cast<std::size_t>(sim::LUZI_BOLT_LENGTH));
    CHECK(bolt.front().sprite == bt_sprite(wh::ids::BtSprite::LUZI_BOLT));
    CHECK(bolt.front().x == px(150));
    CHECK(bolt.front().phase == 0);
    CHECK(bolt.back().x == px(150 - sim::LUZI_BOLT_LENGTH + 1));
    CHECK(bolt.back().phase == 0x8000);

    // Ten past a bounce, the rest of it is still on the way before.
    shot.bt.end_x = px(140);
    shot.bt.before_x = px(140);
    shot.bt.before_y = px(100);
    const std::vector<WorldSprite> bent = sprites_of(shot);
    REQUIRE(bent.size() == bolt.size());
    CHECK(bent.back().x == px(140));
    CHECK(bent.back().y == px(200 - 29));
}
