// SPDX-License-Identifier: GPL-3.0-or-later
// wh::renderer::match_view's vehicles and mounted guns: which picture each
// shows as it stands, leans, drives and acts, what is drawn over it, and what
// the drawing reads from a wh-sim match.
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/renderer/match_view/objects/vehicle_draw.hh>
#include <wh/sim/state/layer.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/team.hh>
#include <wh/sim/state/worm.hh>
#include <wh/sim/vehicles.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

using wh::ids::BtSprite;
using wh::math::Fixed;
using wh::renderer::ImageId;
using wh::renderer::OutlinedDot;
using wh::renderer::WorldImage;
using wh::renderer::WorldSprite;
using wh::renderer::match_view::HudLook;
using wh::renderer::match_view::ObjectDrawError;
using wh::renderer::match_view::ObjectText;
using wh::renderer::match_view::TextImageError;
using wh::renderer::match_view::TextRequest;
using wh::renderer::match_view::TextResult;
using wh::renderer::match_view::VehicleScene;

namespace {

namespace sim = wh::sim;
using sim::VehicleAction;
using sim::VehicleKind;

constexpr std::uint32_t MIRRORED = 0x40000;
constexpr std::int32_t X = 500;
constexpr std::int32_t Y = 300;
constexpr std::int32_t NO_LABELS = 3;
constexpr std::int32_t LEAN_STEP = 0x400;

// Texts are 4 pixels a character by 10; each text object its own image.
class FakePictures final : public wh::renderer::match_view::ObjectPictures {
public:
    struct Drawn {
        ObjectText text;
        std::string string;
        std::int32_t slot;
        friend bool operator==(const Drawn&, const Drawn&) = default;
    };

    std::expected<TextResult, TextImageError> render(ObjectText text, const TextRequest& request) override {
        drawn.push_back({.text = text, .string = std::string(request.text), .slot = request.slot});
        if (refused == text) {
            return std::unexpected(TextImageError::NO_FONT);
        }

        return TextResult{.image = ImageId{static_cast<std::uint32_t>(text) + 1},
                          .width = static_cast<std::int32_t>(request.text.size()) * 4,
                          .height = 10};
    }

    std::vector<Drawn> drawn;
    std::optional<ObjectText> refused;
};

// One as new, standing level and facing right, its labels off.
VehicleScene standing(VehicleKind kind) {
    VehicleScene scene{.x = Fixed::from_int(X),
                       .y = Fixed::from_int(Y),
                       .handle = 2,
                       .block = {.kind = kind, .health = sim::traits_of(kind).health},
                       .water_level = Y + 400};
    scene.labels.tags_left_off = NO_LABELS;
    return scene;
}

template <typename Record>
std::vector<Record> drawn_as(const VehicleScene& scene) {
    FakePictures texts;
    wh::renderer::DrawList list;
    REQUIRE(wh::renderer::match_view::draw_vehicle(scene, texts, list).has_value());
    std::vector<Record> found;
    for (const auto& record : list.records()) {
        if (const auto* const one = std::get_if<Record>(&record)) {
            found.push_back(*one);
        }
    }

    return found;
}

std::vector<WorldSprite> sprites(const VehicleScene& scene) { return drawn_as<WorldSprite>(scene); }

// The picture drawn, whichever way it faces, and its frame of the strip from 0.
struct Shown {
    BtSprite sprite{};
    std::int32_t frame = 0;
    friend bool operator==(const Shown&, const Shown&) = default;
};

Shown shown(const WorldSprite& sprite, std::int32_t frames) {
    // The phase that picks a frame is the least that does.
    return {
        .sprite = static_cast<BtSprite>(sprite.sprite & ~MIRRORED),
        .frame = (sprite.phase - 1) * frames / Fixed::ONE_RAW + ((sprite.phase - 1) * frames % Fixed::ONE_RAW != 0)};
}

// The body's picture, out of a strip of so many frames.
Shown body(const VehicleScene& scene, std::int32_t frames) { return shown(sprites(scene).at(0), frames); }

std::vector<BtSprite> pictures(const VehicleScene& scene) {
    std::vector<BtSprite> names;
    std::ranges::transform(sprites(scene), std::back_inserter(names),
                           [](const WorldSprite& sprite) { return shown(sprite, 1).sprite; });
    return names;
}

// The one of its pictures that is `sprite`.
std::optional<WorldSprite> picture(const VehicleScene& scene, std::uint32_t sprite) {
    for (const WorldSprite& one : sprites(scene)) {
        if ((one.sprite & ~MIRRORED) == sprite) {
            return one;
        }
    }

    return std::nullopt;
}

std::optional<WorldSprite> picture(const VehicleScene& scene, BtSprite sprite) {
    return picture(scene, std::to_underlying(sprite));
}

struct Look {
    VehicleKind kind;
    std::vector<BtSprite> pictures;
    std::int32_t body_frames;  // of its strip, as new and battered
};

std::vector<Look> looks() {
    return {
        {VehicleKind::TANK, {BtSprite::TANK_BODY, BtSprite::TANK_GUN}, 2 * 13 * 4},
        {VehicleKind::HELICOPTER, {BtSprite::HELICOPTER_PARKED, BtSprite::HELICOPTER_GUN}, 2},
        {VehicleKind::MECH, {BtSprite::MECH_STAND}, 2 * 4},
        {VehicleKind::DRILL_BOAT, {BtSprite::DRILL_BOAT, BtSprite::BOAT_DRILL}, 2 * 19 * 4},
        {VehicleKind::ROCKET_CAR, {BtSprite::ROCKET_CAR}, 2 * 13 * 4},
        {VehicleKind::MACHINE_GUN,
         {BtSprite::MACHINE_GUN_STAND, BtSprite::MACHINE_GUN_RAIL, BtSprite::MACHINE_GUN_BARREL},
         13},
        {VehicleKind::SNIPER_RIFLE, {BtSprite::SNIPER_STAND, BtSprite::SNIPER_RAIL, BtSprite::SNIPER_BARREL}, 13},
        {VehicleKind::MORTAR, {BtSprite::MORTAR_STAND, BtSprite::MORTAR_RAIL, BtSprite::MORTAR_BARREL}, 13},
        {VehicleKind::FLAMETHROWER,
         {BtSprite::FLAMETHROWER_STAND, BtSprite::FLAMETHROWER_RAIL, BtSprite::FLAMETHROWER_BARREL},
         13},
        {VehicleKind::DUBSTEP_GUN, {BtSprite::DUBSTEP_STAND, BtSprite::DUBSTEP_RAIL, BtSprite::DUBSTEP_BARREL}, 13}};
}

// A match with a worm of the player's in play beside a Tank.
struct Beside {
    std::unique_ptr<sim::MatchState> match = std::make_unique<sim::MatchState>();
    sim::ObjectId worm_id{};
    sim::ObjectId tank_id{};
    HudLook look{};

    Beside() {
        const sim::ObjectId root = match->objects.add_root(sim::Manager{});
        match->settings.local_player = 1;
        match->setup.bt.on = true;
        match->setup.bt.vehicles.vehicles = 1;
        match->data.frame.water_level = 900;
        match->data.frame.frame = 77;
        match->data.teams.team_count = 2;
        match->data.teams.teams[1].worms[2].health = 100;
        look.palette[7] = 70;
        look.palette[9] = 90;
        sim::Team team{};
        team.block.team = 2;
        team.block.player = 1;
        static_cast<void>(match->objects.add(root, team));
        sim::Worm worm{};
        worm.keys = {.first = 16 * 2 + 3, .second = static_cast<std::uint8_t>(sim::RegistryKind::WORM)};
        worm.entity.block.x = Fixed::from_int(X - 60);
        worm.entity.block.y = Fixed::from_int(Y);
        worm.entity.block.state = std::to_underlying(sim::WormState::IDLE);
        worm.block.team = 2;
        worm.block.slot = 3;
        worm.block.facing = 1;
        worm.block.has_turn = 1;
        worm.block.active = 1;
        worm.block.speech_bank = 4;
        worm_id = match->objects.add(root, worm);
        sim::Vehicle tank{};
        tank.entity.block.x = Fixed::from_int(X);
        tank.entity.block.y = Fixed::from_int(Y);
        tank.block.health = 175;
        tank_id = match->objects.add(root, tank);
        match->world.layers[static_cast<std::size_t>(sim::Layer::VEHICLES)].append(tank_id);
    }

    sim::Worm& worm() { return match->objects.get<sim::Worm>(worm_id); }

    sim::Vehicle& tank() { return match->objects.get<sim::Vehicle>(tank_id); }

    [[nodiscard]] VehicleScene scene(std::string_view climb_key = "E") const {
        const auto& vehicle = match->objects.get<sim::Vehicle>(tank_id);
        return wh::renderer::match_view::vehicle_scene(*match, tank_id, vehicle, vehicle.entity.block, look, {},
                                                       climb_key);
    }
};

}  // namespace

TEST_CASE("each vehicle and mounted gun is drawn as its own pictures, facing right and mirrored to the left",
          "[vehicles]") {
    for (const Look& look : looks()) {
        CAPTURE(std::to_underlying(look.kind));
        VehicleScene scene = standing(look.kind);
        CHECK(pictures(scene) == look.pictures);
        const std::vector<WorldSprite> right = sprites(scene);
        scene.block.facing = -1;
        CHECK(pictures(scene) == look.pictures);
        const std::vector<WorldSprite> left = sprites(scene);
        REQUIRE(left.size() == right.size());
        for (std::size_t part = 0; part < right.size(); ++part) {
            CAPTURE(part);
            CHECK((right[part].sprite & MIRRORED) == 0);
            // As far the other way from its middle, and otherwise alike.
            WorldSprite mirrored = right[part];
            mirrored.sprite |= MIRRORED;
            mirrored.x = Fixed::from_int(2 * X) - right[part].x;
            CHECK(left[part] == mirrored);
        }
    }
}

TEST_CASE("a vehicle with half its health gone shows the battered half of its strip", "[vehicles]") {
    for (const Look& look : looks()) {
        CAPTURE(std::to_underlying(look.kind));
        if (sim::mounted_gun(look.kind)) {
            continue;
        }

        VehicleScene scene = standing(look.kind);
        const std::int32_t whole = sim::traits_of(look.kind).health;
        const Shown fresh = body(scene, look.body_frames);
        CHECK(fresh.frame < look.body_frames / 2);
        scene.block.health = whole / 2 + 1;
        CHECK(body(scene, look.body_frames) == fresh);
        scene.block.health = whole / 2;
        CHECK(body(scene, look.body_frames) ==
              Shown{.sprite = fresh.sprite, .frame = fresh.frame + look.body_frames / 2});
        // A wreck too.
        scene.block.health = 0;
        CHECK(body(scene, look.body_frames).frame == fresh.frame + look.body_frames / 2);
    }

    // A mounted gun has the one look.
    VehicleScene gun = standing(VehicleKind::MORTAR);
    const std::vector<WorldSprite> fresh = sprites(gun);
    gun.block.health = 1;
    CHECK(sprites(gun) == fresh);
}

TEST_CASE("a body leans with the ground, as far as its strip does, and rolls on its wheels", "[vehicles]") {
    constexpr std::int32_t LEANS = 13;
    constexpr std::int32_t ROLLS = 4;
    constexpr std::int32_t FRAMES = 2 * LEANS * ROLLS;
    for (const auto& [kind, leans] : {std::pair(VehicleKind::TANK, LEANS), std::pair(VehicleKind::ROCKET_CAR, LEANS),
                                      std::pair(VehicleKind::DRILL_BOAT, 19)}) {
        CAPTURE(std::to_underlying(kind));
        const std::int32_t frames = 2 * leans * ROLLS;
        VehicleScene scene = standing(kind);
        CHECK(body(scene, frames).frame == leans / 2 * ROLLS);
        scene.block.lean = 2 * LEAN_STEP;
        CHECK(body(scene, frames).frame == (leans / 2 + 2) * ROLLS);
        // Facing left the same ground leans it the other way.
        scene.block.facing = -1;
        CHECK(body(scene, frames).frame == (leans / 2 - 2) * ROLLS);
        scene.block.lean = 0x4000;
        CHECK(body(scene, frames).frame == 0);
        scene.block.facing = 1;
        CHECK(body(scene, frames).frame == (leans - 1) * ROLLS);
    }

    // A frame every three pixels, round after four, and back the other way.
    VehicleScene tank = standing(VehicleKind::TANK);
    const std::int32_t level = LEANS / 2 * ROLLS;
    for (const auto& [pixels, roll] :
         {std::pair(2, 0), std::pair(3, 1), std::pair(11, 3), std::pair(12, 0), std::pair(-3, 3), std::pair(-12, 0)}) {
        CAPTURE(pixels);
        tank.block.rolled = pixels * Fixed::ONE_RAW;
        CHECK(body(tank, FRAMES).frame == level + roll);
    }

    // A mounted gun's platform and rail lean alike.
    VehicleScene gun = standing(VehicleKind::SNIPER_RIFLE);
    gun.block.lean = -LEAN_STEP;
    CHECK(shown(sprites(gun).at(0), LEANS) == Shown{.sprite = BtSprite::SNIPER_STAND, .frame = LEANS / 2 - 1});
    CHECK(shown(sprites(gun).at(1), LEANS) == Shown{.sprite = BtSprite::SNIPER_RAIL, .frame = LEANS / 2 - 1});
}

TEST_CASE("a barrel points along its aim from straight down to straight up", "[vehicles]") {
    constexpr std::int32_t FRAMES = 33;
    for (const VehicleKind kind : {VehicleKind::TANK, VehicleKind::MACHINE_GUN}) {
        CAPTURE(std::to_underlying(kind));
        const std::size_t barrel = kind == VehicleKind::TANK ? 1 : 2;
        VehicleScene scene = standing(kind);
        for (const std::int32_t facing : {1, -1}) {
            scene.block.facing = facing;
            for (const auto& [aim, frame] : {std::pair(0x800, 1), std::pair(0x4000, 8), std::pair(0x8000, 16),
                                             std::pair(0xC000, 24), std::pair(0xF800, 31)}) {
                CAPTURE(facing, aim);
                scene.block.aim = aim;
                const WorldSprite drawn = sprites(scene).at(barrel);
                CHECK(shown(drawn, FRAMES).frame == frame);
                CHECK(((drawn.sprite & MIRRORED) != 0) == (facing < 0));
            }
        }
    }

    // The Tank's gun leans with it: up past upright it points the other way.
    VehicleScene tank = standing(VehicleKind::TANK);
    tank.block.aim = 0x10000;
    tank.block.lean = -4 * LEAN_STEP;
    const WorldSprite over = sprites(tank).at(1);
    CHECK((over.sprite & MIRRORED) != 0);
    CHECK((sprites(tank).at(0).sprite & MIRRORED) == 0);
    CHECK(shown(over, FRAMES).frame == 28);
}

TEST_CASE("the Helicopter's rotor turns while it flies, slowly with nobody at the stick, and is still parked",
          "[vehicles]") {
    constexpr std::int32_t BANKS = 15;
    constexpr std::int32_t ROLLS = 4;
    constexpr std::int32_t FRAMES = 2 * BANKS * ROLLS;
    constexpr std::int32_t LEVEL = BANKS / 2 * ROLLS;
    VehicleScene scene = standing(VehicleKind::HELICOPTER);
    scene.frame = 6;
    CHECK(pictures(scene).at(0) == BtSprite::HELICOPTER_PARKED);
    scene.airborne = true;
    CHECK(body(scene, FRAMES) == Shown{.sprite = BtSprite::HELICOPTER, .frame = LEVEL + 1});
    scene.block.lifting = 1;
    CHECK(body(scene, FRAMES) == Shown{.sprite = BtSprite::HELICOPTER, .frame = LEVEL + 2});
    scene.airborne = false;
    CHECK(body(scene, FRAMES) == Shown{.sprite = BtSprite::HELICOPTER, .frame = LEVEL + 2});
    scene.block.lean = LEAN_STEP;
    CHECK(body(scene, FRAMES).frame == LEVEL + ROLLS + 2);
}

TEST_CASE("the Mech shows the pose of what it does", "[vehicles]") {
    constexpr std::int32_t STAND = 4;
    constexpr std::int32_t WALK = 12;
    constexpr std::int32_t SLAM = 12;
    constexpr std::int32_t JUMP = 8;
    constexpr std::int32_t POUND = 4;
    VehicleScene scene = standing(VehicleKind::MECH);
    const auto pose = [&scene](std::int32_t frames) { return body(scene, 2 * frames); };

    // It breathes as it stands.
    scene.frame = 25;
    CHECK(pose(STAND) == Shown{.sprite = BtSprite::MECH_STAND, .frame = 2});
    scene.block.drive = Fixed::ONE_RAW;
    scene.block.rolled = 13 * Fixed::ONE_RAW;
    CHECK(pose(WALK) == Shown{.sprite = BtSprite::MECH_WALK, .frame = 2});
    scene.block.rolled = -6 * Fixed::ONE_RAW;
    CHECK(pose(WALK) == Shown{.sprite = BtSprite::MECH_WALK, .frame = WALK - 1});

    // Before a jump it goes down on its knees, then comes up.
    const std::int32_t crouch = sim::traits_of(VehicleKind::MECH).crouch;
    scene.block.crouch = crouch;
    CHECK(pose(JUMP) == Shown{.sprite = BtSprite::MECH_JUMP, .frame = 0});
    scene.block.crouch = crouch / 2;
    CHECK(pose(JUMP) == Shown{.sprite = BtSprite::MECH_JUMP, .frame = 1});
    scene.block.crouch = 0;

    // Then rising, falling, and with its jets lit.
    scene.airborne = true;
    scene.rising = true;
    CHECK(pose(JUMP) == Shown{.sprite = BtSprite::MECH_JUMP, .frame = 3});
    scene.rising = false;
    CHECK(pose(JUMP) == Shown{.sprite = BtSprite::MECH_JUMP, .frame = 2});
    scene.block.lifting = 1;
    for (std::uint32_t flicker = 0; flicker < 5; ++flicker) {
        scene.frame = flicker * 3;
        CHECK(pose(JUMP) == Shown{.sprite = BtSprite::MECH_JUMP, .frame = 4 + static_cast<std::int32_t>(flicker % 4)});
    }

    // It pounds with its fists held down, until it has landed.
    scene.block.action = VehicleAction::POUND;
    scene.block.shots_left = 1;
    scene.block.action_frames = 11;
    CHECK(pose(POUND) == Shown{.sprite = BtSprite::MECH_POUND, .frame = 1});
    scene.block.shots_left = 0;
    scene.block.action_frames = 3;
    CHECK(pose(SLAM) == Shown{.sprite = BtSprite::MECH_SLAM, .frame = 8});
    scene.block.action_frames = 100;
    CHECK(pose(SLAM) == Shown{.sprite = BtSprite::MECH_SLAM, .frame = SLAM - 1});

    scene.block.action = VehicleAction::SLAM;
    scene.block.action_frames = 9;
    CHECK(pose(SLAM) == Shown{.sprite = BtSprite::MECH_SLAM, .frame = 4});
    scene.block.action_frames = 100;
    CHECK(pose(SLAM) == Shown{.sprite = BtSprite::MECH_SLAM, .frame = SLAM - 1});
}

TEST_CASE("the Drillboat's drill turns as it bores, behind its hull and leaning with it", "[vehicles]") {
    constexpr std::int32_t TILTS = 19;
    constexpr std::int32_t ROLLS = 4;
    constexpr std::int32_t LEVEL = TILTS / 2 * ROLLS;
    VehicleScene scene = standing(VehicleKind::DRILL_BOAT);
    const auto drill = [&scene] { return shown(sprites(scene).at(1), TILTS * ROLLS); };
    scene.block.action_frames = 6;
    CHECK(drill() == Shown{.sprite = BtSprite::BOAT_DRILL, .frame = LEVEL});
    scene.block.action = VehicleAction::DRILL;
    CHECK(drill() == Shown{.sprite = BtSprite::BOAT_DRILL, .frame = LEVEL + 2});
    scene.block.lean = -LEAN_STEP;
    CHECK(drill().frame == LEVEL - ROLLS + 2);
    // Battered, the drill is the same: only the hull has a second look.
    scene.block.health = 1;
    CHECK(drill().frame == LEVEL - ROLLS + 2);

    const std::vector<WorldSprite> parts = sprites(scene);
    CHECK(parts.at(0).x == parts.at(1).x);
    CHECK(parts.at(0).y == parts.at(1).y);
    CHECK(parts.at(0).key < parts.at(1).key);
}

TEST_CASE("the Rocket Car's flip goes through its sixteen frames over the time the flip takes", "[vehicles]") {
    constexpr std::int32_t FLIP = 16;
    VehicleScene scene = standing(VehicleKind::ROCKET_CAR);
    scene.block.action = VehicleAction::FLIP;
    std::int32_t last = 0;
    for (std::int32_t frame = 0; frame < sim::FLIP_FRAMES; ++frame) {
        CAPTURE(frame);
        scene.block.action_frames = frame;
        REQUIRE(sprites(scene).size() == 1);
        const Shown now = body(scene, 2 * FLIP);
        CHECK(now.sprite == BtSprite::ROCKET_CAR_FLIP);
        CHECK((now.frame == last || now.frame == last + 1));
        last = now.frame;
    }

    CHECK(last == FLIP - 1);
    // It never goes past the last, nor into the battered ones.
    scene.block.action_frames = sim::FLIP_FRAMES + 10;
    CHECK(body(scene, 2 * FLIP).frame == FLIP - 1);
    scene.block.health = 1;
    CHECK(body(scene, 2 * FLIP).frame == 2 * FLIP - 1);
}

TEST_CASE("the Rocket Car's rocket burns at its top speed and through its second jump", "[vehicles]") {
    constexpr std::int32_t LEVEL = 13 / 2 * 4;
    constexpr std::int32_t FRAMES = 2 * 13 * 4;
    const std::int32_t top = sim::traits_of(VehicleKind::ROCKET_CAR).top_speed;
    VehicleScene scene = standing(VehicleKind::ROCKET_CAR);
    scene.frame = 6;
    scene.block.rolled = 3 * Fixed::ONE_RAW;
    scene.block.jumps = 1;
    scene.block.drive = top - 1;
    CHECK(body(scene, FRAMES) == Shown{.sprite = BtSprite::ROCKET_CAR, .frame = LEVEL + 1});
    for (const std::int32_t drive : {top, -top}) {
        scene.block.drive = drive;
        CHECK(body(scene, FRAMES) == Shown{.sprite = BtSprite::ROCKET_CAR_BOOST, .frame = LEVEL + 3});
    }

    scene.block.drive = 0;
    scene.block.jumps = 2;
    CHECK(body(scene, FRAMES).sprite == BtSprite::ROCKET_CAR_BOOST);
}

TEST_CASE("a shot flashes at the muzzle for four frames, but the Flamethrower's and the Dubstep Gun's", "[vehicles]") {
    constexpr std::int32_t FLASHES = 4;
    for (std::size_t kind = 0; kind < sim::VEHICLE_KINDS; ++kind) {
        CAPTURE(kind);
        VehicleScene scene = standing(static_cast<VehicleKind>(kind));
        CHECK_FALSE(picture(scene, BtSprite::MUZZLE_FLASH).has_value());
        scene.block.flash = 3;
        const bool flashes =
            scene.block.kind != VehicleKind::FLAMETHROWER && scene.block.kind != VehicleKind::DUBSTEP_GUN;
        const auto flash = picture(scene, BtSprite::MUZZLE_FLASH);
        CHECK(flash.has_value() == flashes);
        if (!flash) {
            continue;
        }

        CHECK(shown(*flash, FLASHES).frame == 1);
        // Over the barrel and the body.
        CHECK(std::ranges::all_of(sprites(scene), [&](const WorldSprite& part) { return flash->key <= part.key; }));
        // A longer one waits on its first frame.
        scene.block.flash = 9;
        CHECK(shown(picture(scene, BtSprite::MUZZLE_FLASH).value(), FLASHES).frame == 0);
    }

    // Level, it is the barrel's length ahead of the gun's pivot.
    VehicleScene gun = standing(VehicleKind::MACHINE_GUN);
    gun.block.flash = 1;
    const sim::VehicleTraits& traits = sim::traits_of(VehicleKind::MACHINE_GUN);
    const WorldSprite flash = picture(gun, BtSprite::MUZZLE_FLASH).value();
    CHECK(flash.x.whole() == X + traits.gun_x + traits.muzzle);
    CHECK(flash.y.whole() == Y + traits.gun_y);
}

TEST_CASE("the Dubstep Gun's beat goes along its aim in rings as far as it went, and kicks the barrel", "[vehicles]") {
    constexpr std::int32_t BEAT = 12;
    constexpr std::int32_t APART = 26;
    constexpr std::int32_t WAVES = 8;
    VehicleScene scene = standing(VehicleKind::DUBSTEP_GUN);
    const sim::VehicleTraits& traits = sim::traits_of(VehicleKind::DUBSTEP_GUN);
    const auto rings = [&scene] {
        std::vector<WorldSprite> found = sprites(scene);
        std::erase_if(
            found, [](const WorldSprite& sprite) { return sprite.sprite != std::to_underlying(BtSprite::DUB_WAVE); });
        return found;
    };
    const Fixed still = picture(scene, BtSprite::DUBSTEP_BARREL).value().y;
    scene.block.beam = traits.muzzle + 4 * APART + 1;
    CHECK(rings().empty());

    // As it plays: a ring every 26 pixels from the muzzle, wider farther out.
    scene.block.flash = BEAT;
    std::vector<WorldSprite> beat = rings();
    REQUIRE(beat.size() == 5);
    for (std::size_t ring = 0; ring < beat.size(); ++ring) {
        CAPTURE(ring);
        const auto out = static_cast<std::int32_t>(ring);
        CHECK(beat[ring].x.whole() == X + traits.gun_x + traits.muzzle + out * APART);
        CHECK(beat[ring].y.whole() == Y + traits.gun_y);
        CHECK(shown(beat[ring], WAVES).frame == std::min(out, 3));
    }

    CHECK(picture(scene, BtSprite::DUBSTEP_BARREL).value().y == still - Fixed::from_int(2));

    // They move out, open and pass the beam's end one by one.
    scene.block.flash = 1;
    beat = rings();
    REQUIRE(beat.size() == 3);
    CHECK(beat[0].x.whole() == X + traits.gun_x + traits.muzzle + (BEAT - 1) * 3);
    CHECK(shown(beat[0], WAVES).frame == 4);
    CHECK(picture(scene, BtSprite::DUBSTEP_BARREL).value().y == still);

    // Stopped short by what it hit, there are none past that.
    scene.block.flash = BEAT;
    scene.block.beam = traits.muzzle;
    CHECK(rings().empty());

    // The other guns' beams are none, and a shot of theirs moves nothing.
    VehicleScene other = standing(VehicleKind::MACHINE_GUN);
    const Fixed barrel = picture(other, BtSprite::MACHINE_GUN_BARREL).value().y;
    other.block.flash = BEAT;
    other.block.beam = 1000;
    CHECK_FALSE(picture(other, BtSprite::DUB_WAVE).has_value());
    CHECK(picture(other, BtSprite::MACHINE_GUN_BARREL).value().y == barrel);
}

TEST_CASE("only the Tank and the mounted guns show where they aim, while their worm may fire", "[vehicles]") {
    constexpr std::uint32_t LAID = 0x2000000;
    constexpr std::int32_t COLOUR = 3;
    constexpr std::uint32_t CROSSHAIR = LAID + std::to_underlying(wh::ids::Sprite::CRSHAIRR) + COLOUR;
    for (std::size_t kind = 0; kind < sim::VEHICLE_KINDS; ++kind) {
        CAPTURE(kind);
        VehicleScene scene = standing(static_cast<VehicleKind>(kind));
        scene.colour = COLOUR;
        const std::size_t parts = sprites(scene).size();
        CHECK_FALSE(picture(scene, CROSSHAIR).has_value());
        CHECK(drawn_as<OutlinedDot>(scene).empty());
        scene.aiming = true;
        const bool aims = scene.block.kind == VehicleKind::TANK ||
                          (sim::mounted_gun(scene.block.kind) && scene.block.kind != VehicleKind::SNIPER_RIFLE);
        CHECK(picture(scene, CROSSHAIR).has_value() == aims);
        CHECK(sprites(scene).size() == parts + (aims ? 1 : 0));
        CHECK(drawn_as<OutlinedDot>(scene).empty() == (scene.block.kind != VehicleKind::SNIPER_RIFLE));
    }

    // Level, 62 pixels past the muzzle whichever way it faces, a quarter turn
    // round, and up with the aim.
    constexpr std::int32_t OUT = 62;
    const sim::VehicleTraits& traits = sim::traits_of(VehicleKind::MACHINE_GUN);
    const std::int32_t ahead = traits.gun_x + traits.muzzle + OUT;
    VehicleScene gun = standing(VehicleKind::MACHINE_GUN);
    gun.aiming = true;
    const WorldSprite right = picture(gun, wh::ids::team_sprite(wh::ids::Sprite::CRSHAIRR, 0) + LAID).value();
    CHECK(right.x.whole() == X + ahead);
    CHECK(right.y.whole() == Y + traits.gun_y);
    CHECK(right.sprite == LAID + std::to_underlying(wh::ids::Sprite::CRSHAIRR) + MIRRORED);
    gun.block.facing = -1;
    const WorldSprite left = picture(gun, LAID + std::to_underlying(wh::ids::Sprite::CRSHAIRR)).value();
    CHECK(left.x.whole() == X - ahead);
    CHECK(left.sprite == LAID + std::to_underlying(wh::ids::Sprite::CRSHAIRR));
    CHECK(left.phase == right.phase);
    gun.block.aim = 0xC000;
    CHECK(picture(gun, LAID + std::to_underlying(wh::ids::Sprite::CRSHAIRR)).value().y < left.y);
}

TEST_CASE("the mounted Sniper Rifle's laser runs in dots along its aim until the water", "[vehicles]") {
    constexpr std::int32_t APART = 20;
    constexpr std::int32_t REACH = 600;
    VehicleScene scene = standing(VehicleKind::SNIPER_RIFLE);
    const sim::VehicleTraits& traits = sim::traits_of(VehicleKind::SNIPER_RIFLE);
    scene.aiming = true;
    scene.dot_fill = 11;
    scene.dot_outline = 12;
    scene.frame = 2 * APART + 7;
    const std::vector<OutlinedDot> dots = drawn_as<OutlinedDot>(scene);
    REQUIRE(dots.size() == static_cast<std::size_t>((REACH - 7) / APART) + 1);
    CHECK(dots[0].x.whole() == X + traits.gun_x + traits.muzzle + 7);
    CHECK(dots[1].x.whole() == dots[0].x.whole() + APART);
    CHECK(dots[0].y.whole() == Y + traits.gun_y);
    CHECK(dots[0].fill_colour == 11);
    CHECK(dots[0].outline_colour == 12);

    // Nearly straight down it stops at the water.
    scene.block.aim = 0x400;
    const std::vector<OutlinedDot> down = drawn_as<OutlinedDot>(scene);
    CHECK_FALSE(down.empty());
    CHECK(down.size() < dots.size());
    CHECK(std::ranges::all_of(down, [&](const OutlinedDot& dot) { return dot.y.whole() < scene.water_level; }));
    CHECK(down.back().y.whole() >= scene.water_level - APART - 1);
}

TEST_CASE("one that comes down has a parachute over it, swaying", "[vehicles]") {
    constexpr std::int32_t FRAMES = 8;
    for (const VehicleKind kind : {VehicleKind::TANK, VehicleKind::MORTAR}) {
        VehicleScene scene = standing(kind);
        CHECK_FALSE(picture(scene, BtSprite::VEHICLE_PARACHUTE).has_value());
        scene.block.parachute = 1;
        for (const auto& [frame, sway] :
             {std::pair(0U, 0), std::pair(5U, 0), std::pair(6U, 1), std::pair(47U, 7), std::pair(48U, 0)}) {
            scene.frame = frame;
            const auto parachute = picture(scene, BtSprite::VEHICLE_PARACHUTE);
            REQUIRE(parachute.has_value());
            CHECK(shown(parachute.value(), FRAMES).frame == sway);
            CHECK(parachute.value().x == scene.x);
            CHECK(parachute.value().y.whole() < Y - sim::traits_of(kind).height / 2);
        }
    }
}

TEST_CASE("a wreck burns along its length until it blows up, but not under water", "[vehicles]") {
    const auto flames = [](const VehicleScene& scene) {
        std::vector<WorldSprite> found = sprites(scene);
        std::erase_if(found, [](const WorldSprite& sprite) {
            return sprite.sprite != std::to_underlying(wh::ids::Sprite::FLAME1) &&
                   sprite.sprite != std::to_underlying(wh::ids::Sprite::FLAME2);
        });
        return found;
    };
    VehicleScene scene = standing(VehicleKind::TANK);
    scene.block.health = 0;
    CHECK(flames(scene).empty());
    scene.block.wrecked = 30;
    scene.frame = 30;
    const std::vector<WorldSprite> burning = flames(scene);
    REQUIRE(burning.size() == 3);
    const std::int32_t apart = sim::traits_of(VehicleKind::TANK).width / 3;
    CHECK(burning[0].x.whole() == X - apart);
    CHECK(burning[1].x.whole() == X);
    CHECK(burning[2].x.whole() == X + apart);
    CHECK(burning[0].sprite == std::to_underlying(wh::ids::Sprite::FLAME2));
    CHECK(burning[1].sprite == std::to_underlying(wh::ids::Sprite::FLAME1));
    // Each flickers on its own, round every 24 frames.
    CHECK(burning[0].phase == 6 * Fixed::ONE_RAW / 24);
    CHECK(burning[1].phase == 13 * Fixed::ONE_RAW / 24);
    CHECK(burning[2].phase == 20 * Fixed::ONE_RAW / 24);
    scene.frame += 24;
    CHECK(flames(scene) == burning);
    scene.drowned = true;
    CHECK(flames(scene).empty());
}

TEST_CASE("a vehicle is labelled with its health, in its worm's colour, and with the key that climbs in",
          "[vehicles]") {
    constexpr std::int32_t PLAIN = 7;
    constexpr std::int32_t PROMPT = 6;
    using Drawn = FakePictures::Drawn;
    VehicleScene scene = standing(VehicleKind::TANK);
    const auto texts = [&scene] {
        FakePictures pictures;
        wh::renderer::DrawList list;
        REQUIRE(wh::renderer::match_view::draw_vehicle(scene, pictures, list).has_value());
        return pictures.drawn;
    };
    CHECK(texts().empty());
    scene.labels.tags_left_off = 0;
    scene.colour = 2;
    CHECK(texts() == std::vector<Drawn>{{ObjectText::VEHICLE_HEALTH, "175", PLAIN}});
    scene.block.team = 1;
    CHECK(texts() == std::vector<Drawn>{{ObjectText::VEHICLE_HEALTH, "175", 2}});
    // A wide match's colours come after WA.exe's table.
    scene.colour = 7;
    CHECK(texts() == std::vector<Drawn>{{ObjectText::VEHICLE_HEALTH, "175", 11}});
    scene.block.team = 0;
    scene.climb_key = "E";
    CHECK(texts() == std::vector<Drawn>{{ObjectText::VEHICLE_HEALTH, "175", PLAIN},
                                        {ObjectText::VEHICLE_PROMPT, "Press E", PROMPT}});

    // The health is under it, the prompt over it.
    scene.labels.background = 5;
    const std::vector<WorldImage> labels = drawn_as<WorldImage>(scene);
    REQUIRE(labels.size() == 2);
    CHECK(labels[0].x == scene.x);
    CHECK(labels[0].y.whole() > Y + sim::traits_of(VehicleKind::TANK).height / 2);
    CHECK(labels[1].y.whole() < Y - sim::traits_of(VehicleKind::TANK).height / 2);
    CHECK(labels[1].image == ImageId{std::to_underlying(ObjectText::VEHICLE_PROMPT) + 1U});
    CHECK(labels[1].source_right == 7 * 4);
    CHECK(labels[1].source_bottom == 10);

    // The prompt shows with the tags off too; a wreck, and one under water,
    // have neither.
    scene.labels.tags_left_off = NO_LABELS;
    CHECK(texts() == std::vector<Drawn>{{ObjectText::VEHICLE_PROMPT, "Press E", PROMPT}});
    scene.labels.tags_left_off = 0;
    scene.block.wrecked = 1;
    CHECK(texts().empty());
    scene.block.wrecked = 0;
    scene.drowned = true;
    CHECK(texts().empty());
}

TEST_CASE("a vehicle's label the font refuses is the drawing's refusal", "[vehicles]") {
    VehicleScene scene = standing(VehicleKind::TANK);
    scene.labels.tags_left_off = 0;
    scene.climb_key = "E";
    for (const ObjectText refused : {ObjectText::VEHICLE_HEALTH, ObjectText::VEHICLE_PROMPT}) {
        FakePictures pictures;
        pictures.refused = refused;
        wh::renderer::DrawList list;
        CHECK(wh::renderer::match_view::draw_vehicle(scene, pictures, list) ==
              std::unexpected(ObjectDrawError::TEXT_NO_FONT));
        // The vehicle itself is drawn.
        CHECK(std::ranges::any_of(list.records(),
                                  [](const auto& record) { return std::holds_alternative<WorldSprite>(record); }));
    }
}

TEST_CASE("a vehicle's scene reads its block, how it moves, the match's frame and its water", "[vehicles]") {
    Beside beside;
    sim::Vehicle& tank = beside.tank();
    tank.block.handle_slot = 5;
    beside.match->data.handles.handle_to_slot[5] = 9;
    VehicleScene scene = beside.scene();
    CHECK(scene.x == Fixed::from_int(X));
    CHECK(scene.y == Fixed::from_int(Y));
    CHECK(scene.handle == 9);
    CHECK(scene.block.health == 175);
    CHECK(scene.frame == 77);
    CHECK(scene.water_level == 900);
    CHECK(scene.dot_fill == 90);
    CHECK(scene.dot_outline == 70);
    CHECK_FALSE(scene.airborne);
    CHECK_FALSE(scene.rising);
    CHECK_FALSE(scene.drowned);
    CHECK_FALSE(scene.aiming);

    // Off the ground: falling or rising half a pixel a frame, or in a jump.
    tank.entity.block.speed_y = Fixed::from_raw(Fixed::ONE_RAW / 2 - 1);
    CHECK_FALSE(beside.scene().airborne);
    tank.entity.block.speed_y = Fixed::from_raw(Fixed::ONE_RAW / 2);
    CHECK(beside.scene().airborne);
    CHECK_FALSE(beside.scene().rising);
    tank.entity.block.speed_y = Fixed::from_int(-1);
    CHECK(beside.scene().airborne);
    CHECK(beside.scene().rising);
    // Bobbing on the water it is not.
    tank.block.afloat = 1;
    CHECK_FALSE(beside.scene().airborne);
    tank.block.afloat = 0;
    tank.entity.block.speed_y = Fixed{};
    tank.block.jumps = 1;
    CHECK(beside.scene().airborne);
    tank.entity.block.drowned = 1;
    CHECK(beside.scene().drowned);
}

TEST_CASE("a vehicle aims in its worm's colour while that worm has the turn", "[vehicles]") {
    Beside beside;
    beside.tank().block.team = 2;
    beside.tank().block.worm = 3;
    CHECK(beside.scene().colour == 4);
    CHECK(beside.scene().aiming);
    beside.worm().block.active = 0;
    CHECK_FALSE(beside.scene().aiming);
    CHECK(beside.scene().colour == 4);
    beside.worm().block.active = 1;
    beside.worm().block.has_turn = 0;
    CHECK_FALSE(beside.scene().aiming);
}

TEST_CASE("the climb-in key shows over the vehicle the turn's worm of a player here could take", "[vehicles]") {
    Beside beside;
    CHECK(beside.scene("E").climb_key == "E");
    CHECK(beside.scene("").climb_key.empty());

    // Another machine's worm has it told there.
    beside.match->settings.local_player = 0;
    CHECK(beside.scene().climb_key.empty());
    beside.match->settings.local_player = 1;

    // Not out of its turn, nor in the air, nor out of its reach.
    beside.worm().block.has_turn = 0;
    CHECK(beside.scene().climb_key.empty());
    beside.worm().block.has_turn = 1;
    beside.worm().entity.block.state = std::to_underlying(sim::WormState::JUMPING);
    CHECK(beside.scene().climb_key.empty());
    beside.worm().entity.block.state = std::to_underlying(sim::WormState::IDLE);
    beside.worm().entity.block.x = Fixed::from_int(X - 200);
    CHECK(beside.scene().climb_key.empty());
    beside.worm().entity.block.x = Fixed::from_int(X - 60);
    CHECK_FALSE(beside.scene().climb_key.empty());

    // The team that counts is the worm's own, whoever plays the others.
    sim::Team others{};
    others.block.team = 1;
    others.block.player = 0;
    beside.match->objects.add(beside.match->objects.root(), others);
    CHECK(beside.scene().climb_key == "E");
    beside.match->data.teams.teams[0].worms[2].health = 100;
    beside.worm().block.team = 1;
    CHECK(beside.scene().climb_key.empty());
    beside.worm().block.team = 2;

    // A worm on its way out of the match takes none.
    const auto worm = std::ranges::find_if(
        beside.match->objects, [](const auto& node) { return std::holds_alternative<sim::Worm>(node.kind); });
    worm->removed = true;
    CHECK(beside.scene().climb_key.empty());
    worm->removed = false;

    // Of two in reach only the one it would take: the nearer.
    sim::Vehicle nearer = beside.tank();
    nearer.entity.block.x = Fixed::from_int(X - 20);
    const sim::ObjectId other = beside.match->objects.add(beside.match->objects.root(), nearer);
    beside.match->world.layers[static_cast<std::size_t>(sim::Layer::VEHICLES)].append(other);
    CHECK(beside.scene().climb_key.empty());
    beside.match->objects.get<sim::Vehicle>(other).block.wrecked = 1;
    CHECK(beside.scene().climb_key == "E");
}

TEST_CASE("while a Dubstep Gun plays, every vehicle hops to it", "[vehicles]") {
    Beside beside;
    sim::Vehicle gun{};
    gun.block.kind = VehicleKind::DUBSTEP_GUN;
    gun.block.action = VehicleAction::BURST;
    gun.block.action_frames = 60;  // the middle of a hop
    const sim::ObjectId id = beside.match->objects.add(beside.match->objects.root(), gun);
    beside.match->world.layers[static_cast<std::size_t>(sim::Layer::VEHICLES)].append(id);
    const std::int32_t hop = sim::dance_hop(*beside.match);
    REQUIRE(hop > 0);
    CHECK(beside.scene().y == Fixed::from_int(Y - hop));
    beside.match->objects.get<sim::Vehicle>(id).block.action = VehicleAction::NONE;
    CHECK(beside.scene().y == Fixed::from_int(Y));
}
