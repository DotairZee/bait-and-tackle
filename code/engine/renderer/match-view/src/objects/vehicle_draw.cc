// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/renderer/match_view/objects/vehicle_draw.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/ids/teams.hh>
#include <wh/math/angle.hh>
#include <wh/math/wrapping.hh>
#include <wh/renderer/match_view/objects/objects_binding.hh>
#include <wh/sim/state/team.hh>
#include <wh/sim/state/worm.hh>
#include <wh/sim/vehicles.hh>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <utility>
#include <variant>

namespace wh::renderer::match_view {

namespace {

using ids::BtSprite;
using math::Fixed;
using sim::VehicleAction;
using sim::VehicleKind;

constexpr std::uint32_t MIRRORED = 0x40000;

// Each of its records' depths, nearest last. Its worm, in its seat, is behind
// all of them (worm_draw.cc's 0xD0000).
constexpr std::int32_t FIRST_KEY = 0xC4000;
constexpr std::int32_t A_VEHICLE = 8;
enum class Depth : std::int32_t {
    FLASH = 0,
    WAVE = 1,
    FIRE = 2,
    BARREL = 3,
    BODY = 4,
    GUN_BEHIND = 5,
    PARACHUTE = 6,
};
// The rail of a gun's platform, behind its worm.
constexpr std::int32_t RAIL_KEY = 0xD8000;
constexpr std::int32_t LABEL_KEY = 0xC2000;
constexpr std::int32_t AIM_KEY = 0x10000;
constexpr std::int32_t LASER_KEY = 0x160000;

// Frame `index` of a strip of `count`, and going round.
std::int32_t frame_of(std::int32_t index, std::int32_t count) {
    return math::wrapping_mul(index, Fixed::ONE_RAW) / count + 1;
}

std::int32_t going_round(std::int32_t index, std::int32_t count) {
    return frame_of(((index % count) + count) % count, count);
}

// A picture of a strip, so far from the vehicle's middle, facing right.
struct Part {
    BtSprite sprite = BtSprite::TANK_BODY;
    std::int32_t phase = 0;
    std::int32_t x = 0;
    std::int32_t y = 0;
    Depth depth = Depth::BODY;
};

void put(const VehicleScene& vehicle, const Part& part, renderer::DrawList& list) {
    const bool left = vehicle.block.facing < 0;
    static_cast<void>(list.push(renderer::WorldSprite{
        .key = renderer::SortKey{FIRST_KEY + vehicle.handle * A_VEHICLE + std::to_underlying(part.depth)},
        .x = vehicle.x + Fixed::from_int(left ? -part.x : part.x),
        .y = vehicle.y + Fixed::from_int(part.y),
        .sprite = std::to_underlying(part.sprite) | (left ? MIRRORED : 0U),
        .phase = part.phase}));
}

// How far down from the vehicle's middle a picture's is: `height` tall, it has
// the vehicle's foot at its row `ground`.
std::int32_t standing(const VehicleScene& vehicle, std::int32_t height, std::int32_t ground) {
    return sim::traits_of(vehicle.block.kind).height / 2 + vehicle.block.sag + height / 2 - ground;
}

// Every strip has its frames twice: as new, then battered, which it is with
// half its health gone.
constexpr std::int32_t LOOKS = 2;

std::int32_t look_of(const VehicleScene& vehicle) {
    return vehicle.block.health * 2 <= sim::traits_of(vehicle.block.kind).health ? 1 : 0;
}

// Frame `index` of a strip that has `count` for each look.
std::int32_t worn_frame(const VehicleScene& vehicle, std::int32_t index, std::int32_t count) {
    return frame_of(look_of(vehicle) * count + index, LOOKS * count);
}

std::int32_t wrapped(std::int32_t index, std::int32_t count) { return ((index % count) + count) % count; }

// The bodies are drawn at an odd number of `leans`, 0x400 of a turn apart, each
// with `rolls` frames of its wheels going round.
constexpr std::int32_t LEANS = 13;

std::int32_t leaning(const VehicleScene& vehicle, std::int32_t leans, std::int32_t roll, std::int32_t rolls) {
    constexpr std::int32_t STEP = 0x400;
    const std::int32_t lean = vehicle.block.facing * vehicle.block.lean + leans / 2 * STEP + STEP / 2;
    return std::clamp(lean / STEP, 0, leans - 1) * rolls + wrapped(roll, rolls);
}

struct Point {
    Fixed x;
    Fixed y;
};

Point gun_pivot(const VehicleScene& vehicle) {
    const sim::VehicleTraits& traits = sim::traits_of(vehicle.block.kind);
    const sim::VehiclePoint at =
        sim::vehicle_point(vehicle.block, {.x = vehicle.x, .y = vehicle.y}, traits.gun_x, traits.gun_y);
    return {.x = at.x, .y = at.y};
}

// Its gun, which turns where it is fixed however the body leans.
void put_gun(const VehicleScene& vehicle, BtSprite sprite, std::int32_t phase, bool left, renderer::DrawList& list) {
    const Point pivot = gun_pivot(vehicle);
    static_cast<void>(list.push(renderer::WorldSprite{
        .key = renderer::SortKey{FIRST_KEY + vehicle.handle * A_VEHICLE + std::to_underlying(Depth::BARREL)},
        .x = pivot.x,
        .y = pivot.y,
        .sprite = std::to_underlying(sprite) | (left ? MIRRORED : 0U),
        .phase = phase}));
}

// A body whose strips lean about its foot, wherever that is as it leans about
// another point. The strip has the foot at its row `ground` and its middle.
struct Body {
    BtSprite sprite = BtSprite::TANK_BODY;
    std::int32_t phase = 0;
    std::int32_t height = 0;
    std::int32_t ground = 0;
    std::int32_t across = 0;  // from the foot to the picture's middle
    Depth depth = Depth::BODY;
};

void put_body(const VehicleScene& vehicle, const Body& body, renderer::DrawList& list) {
    const bool left = vehicle.block.facing < 0;
    const sim::VehiclePoint foot = sim::vehicle_point(vehicle.block, {.x = vehicle.x, .y = vehicle.y}, 0,
                                                      sim::traits_of(vehicle.block.kind).height / 2);
    static_cast<void>(list.push(renderer::WorldSprite{
        .key = renderer::SortKey{FIRST_KEY + vehicle.handle * A_VEHICLE + std::to_underlying(body.depth)},
        .x = foot.x + Fixed::from_int(left ? -body.across : body.across),
        .y = foot.y + Fixed::from_int(body.height / 2 - body.ground),
        .sprite = std::to_underlying(body.sprite) | (left ? MIRRORED : 0U),
        .phase = body.phase}));
}

std::int32_t turn_of(const VehicleScene& vehicle, std::int32_t pixels) {
    return vehicle.block.rolled / (pixels * Fixed::ONE_RAW);
}

// A barrel along its aim: a strip has 33 frames from straight down to straight
// up. One that leans past upright points the other way.
void put_barrel(const VehicleScene& vehicle, BtSprite sprite, renderer::DrawList& list) {
    constexpr std::int32_t STEPS = 32;
    constexpr std::int32_t HALF_TURN = 0x8000;
    constexpr std::int32_t STEP = HALF_TURN / STEPS;
    const sim::VehicleAim aim = sim::vehicle_aim(vehicle.block);
    const bool left = aim.dx.raw() < 0;
    const auto up = static_cast<std::int32_t>(math::atan2(left ? -aim.dx : aim.dx, aim.dy).units);
    put_gun(vehicle, sprite, frame_of(std::clamp((up + STEP / 2) / STEP, 0, STEPS), STEPS + 1), left, list);
}

// The frames of the wheels going round, and how far each rolls.
constexpr std::int32_t ROLLS = 4;
constexpr std::int32_t ROLL_PIXELS = 3;

void draw_tank(const VehicleScene& vehicle, renderer::DrawList& list) {
    put_body(
        vehicle,
        {.sprite = BtSprite::TANK_BODY,
         .phase = worn_frame(vehicle, leaning(vehicle, LEANS, turn_of(vehicle, ROLL_PIXELS), ROLLS), LEANS * ROLLS),
         .height = 128,
         .ground = 92},
        list);
    put_barrel(vehicle, BtSprite::TANK_GUN, list);
}

void draw_helicopter(const VehicleScene& vehicle, renderer::DrawList& list) {
    // It banks 40 degrees either way.
    constexpr std::int32_t BANKS = 15;
    // Its strips turn about its middle, so far above their own.
    constexpr std::int32_t MIDDLE = 7;
    const sim::VehicleBlock& block = vehicle.block;
    Part body{.sprite = BtSprite::HELICOPTER_PARKED, .phase = worn_frame(vehicle, 0, 1), .y = -MIDDLE};
    if (block.lifting != 0 || vehicle.airborne) {
        // With nobody at the stick the rotor only drifts round.
        const auto turn = static_cast<std::int32_t>(vehicle.frame >> (block.lifting != 0 ? 0U : 2U));
        body.sprite = BtSprite::HELICOPTER;
        body.phase = worn_frame(vehicle, leaning(vehicle, BANKS, turn, ROLLS), BANKS * ROLLS);
    }

    put(vehicle, body, list);
    put_gun(vehicle, BtSprite::HELICOPTER_GUN, 1, block.facing < 0, list);
}

void draw_mech(const VehicleScene& vehicle, renderer::DrawList& list) {
    constexpr std::int32_t WALK = 12;
    constexpr std::int32_t STAND = 4;
    constexpr std::int32_t SLAM = 12;
    constexpr std::int32_t JUMP = 8;
    constexpr std::int32_t POUND = 4;
    // The strip's frames: rising, its jets lit, and its fists on the ground.
    constexpr std::int32_t RISES = 2;
    constexpr std::int32_t JETS = 4;
    constexpr std::int32_t DOWN = 7;
    constexpr std::int32_t STRIDE_PIXELS = 6;
    constexpr std::uint32_t BREATHES = 12;
    const sim::VehicleBlock& block = vehicle.block;
    Part body{.sprite = BtSprite::MECH_STAND,
              .phase = worn_frame(vehicle, static_cast<std::int32_t>(vehicle.frame / BREATHES) % STAND, STAND),
              .y = standing(vehicle, 144, 124)};
    if (block.action == VehicleAction::SLAM) {
        body.sprite = BtSprite::MECH_SLAM;
        body.phase = worn_frame(vehicle, std::min(block.action_frames / 2, SLAM - 1), SLAM);
    } else if (block.action == VehicleAction::POUND && block.shots_left > 0) {
        body.sprite = BtSprite::MECH_POUND;
        body.phase = worn_frame(vehicle, block.action_frames / 2 % POUND, POUND);
    } else if (block.action == VehicleAction::POUND) {
        body.sprite = BtSprite::MECH_SLAM;
        body.phase = worn_frame(vehicle, std::min(DOWN + block.action_frames / 3, SLAM - 1), SLAM);
    } else if (vehicle.airborne) {
        const auto flicker = static_cast<std::int32_t>(vehicle.frame / 3 % (JUMP - JETS));
        body.sprite = BtSprite::MECH_JUMP;
        body.phase = worn_frame(vehicle,
                                block.lifting != 0 ? JETS + flicker
                                : vehicle.rising   ? RISES + 1
                                                   : RISES,
                                JUMP);
    } else if (block.crouch != 0) {
        // Down on its knees, then on its way up.
        body.sprite = BtSprite::MECH_JUMP;
        body.phase = worn_frame(vehicle, block.crouch > sim::traits_of(block.kind).crouch / 2 ? 0 : 1, JUMP);
    } else if (block.drive != 0) {
        body.sprite = BtSprite::MECH_WALK;
        body.phase = worn_frame(vehicle, wrapped(turn_of(vehicle, STRIDE_PIXELS), WALK), WALK);
    }

    put(vehicle, body, list);
}

void draw_drill_boat(const VehicleScene& vehicle, renderer::DrawList& list) {
    // It tilts along its tunnel, 50 degrees either way, its drill with it.
    constexpr std::int32_t TILTS = 19;
    constexpr std::int32_t HEIGHT = 176;
    constexpr std::int32_t GROUND = 110;
    const sim::VehicleBlock& block = vehicle.block;
    put_body(
        vehicle,
        {.sprite = BtSprite::DRILL_BOAT,
         .phase = worn_frame(vehicle, leaning(vehicle, TILTS, turn_of(vehicle, ROLL_PIXELS), ROLLS), TILTS * ROLLS),
         .height = HEIGHT,
         .ground = GROUND},
        list);
    const std::int32_t turn = block.action == VehicleAction::DRILL ? block.action_frames : 0;
    put_body(vehicle,
             {.sprite = BtSprite::BOAT_DRILL,
              .phase = frame_of(leaning(vehicle, TILTS, turn, ROLLS), TILTS * ROLLS),
              .height = HEIGHT,
              .ground = GROUND,
              .depth = Depth::GUN_BEHIND},
             list);
}

void draw_rocket_car(const VehicleScene& vehicle, renderer::DrawList& list) {
    constexpr std::int32_t FLIP = 16;
    // Its jet's flame is in the picture, so its middle is not the car's.
    constexpr std::int32_t MIDDLE = 8;
    const sim::VehicleBlock& block = vehicle.block;
    if (block.action == VehicleAction::FLIP) {
        const std::int32_t turned = std::min(block.action_frames * FLIP / sim::FLIP_FRAMES, FLIP - 1);
        put(vehicle, {.sprite = BtSprite::ROCKET_CAR_FLIP, .phase = worn_frame(vehicle, turned, FLIP)}, list);
        return;
    }

    const bool boosts = std::abs(block.drive) >= sim::traits_of(block.kind).top_speed || block.jumps > 1;
    const std::int32_t turn = boosts ? static_cast<std::int32_t>(vehicle.frame / 2) : turn_of(vehicle, ROLL_PIXELS);
    put_body(vehicle,
             {.sprite = boosts ? BtSprite::ROCKET_CAR_BOOST : BtSprite::ROCKET_CAR,
              .phase = worn_frame(vehicle, leaning(vehicle, LEANS, turn, ROLLS), LEANS * ROLLS),
              .height = 112,
              .ground = 80,
              .across = -MIDDLE},
             list);
}

BtSprite stand_of(VehicleKind kind) {
    const auto after =
        static_cast<std::uint32_t>(std::to_underlying(kind) - std::to_underlying(VehicleKind::MACHINE_GUN));
    // The stands and the barrels take turns in the list.
    return static_cast<BtSprite>(std::to_underlying(BtSprite::MACHINE_GUN_STAND) + 2 * after);
}

BtSprite barrel_of(VehicleKind kind) { return static_cast<BtSprite>(std::to_underlying(stand_of(kind)) + 1); }

BtSprite rail_of(VehicleKind kind) {
    return static_cast<BtSprite>(
        std::to_underlying(BtSprite::MACHINE_GUN_RAIL) +
        static_cast<std::uint32_t>(std::to_underlying(kind) - std::to_underlying(VehicleKind::MACHINE_GUN)));
}

void draw_mounted_gun(const VehicleScene& vehicle, renderer::DrawList& list) {
    // The Dubstep Gun jumps to its own beat.
    constexpr std::int32_t KICK = 8;
    const sim::VehicleBlock& block = vehicle.block;
    const std::int32_t phase = frame_of(leaning(vehicle, LEANS, 0, 1), LEANS);
    const std::int32_t down = standing(vehicle, 72, 52);
    put(vehicle, {.sprite = stand_of(block.kind), .phase = phase, .y = down}, list);
    static_cast<void>(list.push(
        renderer::WorldSprite{.key = renderer::SortKey{RAIL_KEY + vehicle.handle},
                              .x = vehicle.x,
                              .y = vehicle.y + Fixed::from_int(down),
                              .sprite = std::to_underlying(rail_of(block.kind)) | (block.facing < 0 ? MIRRORED : 0U),
                              .phase = phase}));
    const bool kicks = block.kind == VehicleKind::DUBSTEP_GUN && block.flash > KICK;
    VehicleScene kicked = vehicle;
    kicked.y -= Fixed::from_int(kicks ? 2 : 0);
    put_barrel(kicked, barrel_of(block.kind), list);
}

// So many pixels from its gun's pivot, along its aim.
Point along_aim(const VehicleScene& vehicle, std::int32_t pixels) {
    const Point pivot = gun_pivot(vehicle);
    const sim::VehicleAim aim = sim::vehicle_aim(vehicle.block);
    return {.x = pivot.x + Fixed::from_raw(math::wrapping_mul(aim.dx.raw(), pixels)),
            .y = pivot.y + Fixed::from_raw(math::wrapping_mul(aim.dy.raw(), pixels))};
}

void put_at(const VehicleScene& vehicle, const Point& at, BtSprite sprite, std::int32_t phase, Depth depth,
            renderer::DrawList& list) {
    static_cast<void>(list.push(renderer::WorldSprite{
        .key = renderer::SortKey{FIRST_KEY + vehicle.handle * A_VEHICLE + std::to_underlying(depth)},
        .x = at.x,
        .y = at.y,
        .sprite = std::to_underlying(sprite),
        .phase = phase}));
}

// The flash at its muzzle, and the Dubstep Gun's beat: rings along the way it
// went, wider farther out, that open as they fade.
void draw_shots(const VehicleScene& vehicle, renderer::DrawList& list) {
    constexpr std::int32_t FLASHES = 4;
    constexpr std::int32_t WAVES = 8;
    constexpr std::int32_t BEAT_FLASH = 12;
    constexpr std::int32_t APART = 26;
    constexpr std::int32_t WAVE_SPEED = 3;
    const sim::VehicleBlock& block = vehicle.block;
    const std::int32_t muzzle = sim::traits_of(block.kind).muzzle;
    if (block.kind == VehicleKind::DUBSTEP_GUN) {
        const std::int32_t since = BEAT_FLASH - block.flash;
        for (std::int32_t out = muzzle + since * WAVE_SPEED; block.flash > 0 && out < block.beam; out += APART) {
            const std::int32_t ring = (out - muzzle) / APART;
            put_at(vehicle, along_aim(vehicle, out), BtSprite::DUB_WAVE,
                   frame_of(std::min(since / 3 + std::min(ring, 3), WAVES - 1), WAVES), Depth::WAVE, list);
        }

        return;
    }

    if (block.flash > 0 && block.kind != VehicleKind::FLAMETHROWER) {
        put_at(vehicle, along_aim(vehicle, muzzle), BtSprite::MUZZLE_FLASH,
               frame_of(std::clamp(FLASHES - block.flash, 0, FLASHES - 1), FLASHES), Depth::FLASH, list);
    }
}

void draw_parachute(const VehicleScene& vehicle, renderer::DrawList& list) {
    constexpr std::int32_t FRAMES = 8;
    constexpr std::uint32_t SWAYS = 6;
    // Its cords meet so far below its picture's middle.
    constexpr std::int32_t CORDS = 38;
    if (vehicle.block.parachute != 0) {
        put(vehicle,
            {.sprite = BtSprite::VEHICLE_PARACHUTE,
             .phase = going_round(static_cast<std::int32_t>(vehicle.frame / SWAYS), FRAMES),
             .y = -(sim::traits_of(vehicle.block.kind).height / 2) - CORDS,
             .depth = Depth::PARACHUTE},
            list);
    }
}

// Flames along a wreck, until it blows up.
void draw_burning(const VehicleScene& vehicle, renderer::DrawList& list) {
    constexpr std::int32_t FLAMES = 3;
    constexpr std::uint32_t FLICKER = 24;
    constexpr std::uint32_t APART = 7;
    if (vehicle.block.wrecked == 0 || vehicle.drowned) {
        return;
    }

    const sim::VehicleTraits& traits = sim::traits_of(vehicle.block.kind);
    for (std::int32_t flame = 0; flame < FLAMES; ++flame) {
        const std::uint32_t frame = (vehicle.frame + static_cast<std::uint32_t>(flame) * APART) % FLICKER;
        static_cast<void>(list.push(renderer::WorldSprite{
            .key = renderer::SortKey{FIRST_KEY + vehicle.handle * A_VEHICLE + std::to_underlying(Depth::FIRE)},
            .x = vehicle.x + Fixed::from_int((flame - 1) * traits.width / 3),
            .y = vehicle.y - Fixed::from_int(traits.height / 4),
            .sprite = std::to_underlying(flame == 1 ? ids::Sprite::FLAME1 : ids::Sprite::FLAME2),
            .phase = static_cast<std::int32_t>(frame * static_cast<std::uint32_t>(Fixed::ONE_RAW) / FLICKER)}));
    }
}

// A dot every 20 pixels from the frame's place in the cycle, as the laser
// sight's.
void draw_laser(const VehicleScene& vehicle, renderer::DrawList& list) {
    constexpr std::int32_t CYCLE = 20;
    constexpr std::int32_t REACH = 600;
    const std::int32_t muzzle = sim::traits_of(vehicle.block.kind).muzzle;
    for (auto step = static_cast<std::int32_t>(vehicle.frame % CYCLE); step <= REACH; step += CYCLE) {
        const Point at = along_aim(vehicle, muzzle + step);
        if (at.y.whole() >= vehicle.water_level) {
            return;
        }

        static_cast<void>(list.push(renderer::OutlinedDot{.key = renderer::SortKey{LASER_KEY},
                                                          .fill_colour = vehicle.dot_fill,
                                                          .outline_colour = vehicle.dot_outline,
                                                          .x = at.x,
                                                          .y = at.y}));
    }
}

void draw_aim(const VehicleScene& vehicle, renderer::DrawList& list) {
    constexpr std::uint32_t LAID = 0x2000000;
    constexpr std::int32_t PHASE_BITS = 0xFFFF;
    constexpr std::int32_t OUT = 62;
    const VehicleKind kind = vehicle.block.kind;
    if (!vehicle.aiming || !(sim::mounted_gun(kind) || kind == VehicleKind::TANK)) {
        return;
    }

    if (kind == VehicleKind::SNIPER_RIFLE) {
        draw_laser(vehicle, list);
        return;
    }

    const Point at = along_aim(vehicle, sim::traits_of(kind).muzzle + OUT);
    const sim::VehicleAim aim = sim::vehicle_aim(vehicle.block);
    const bool left = aim.dx.raw() < 0;
    const math::Angle up = math::atan2(left ? -aim.dx : aim.dx, aim.dy);
    static_cast<void>(list.push(renderer::WorldSprite{
        .key = renderer::SortKey{AIM_KEY},
        .x = at.x,
        .y = at.y,
        .sprite = LAID + ids::team_sprite(ids::Sprite::CRSHAIRR, vehicle.colour) + (left ? 0U : MIRRORED),
        .phase = math::wrapping_mul(up.units, 4) & PHASE_BITS}));
}

// Its health under it, or over its worm's tags' place when it is empty, and
// the key to climb in with.
std::expected<void, ObjectDrawError> draw_labels(const VehicleScene& vehicle, ObjectPictures& texts,
                                                 renderer::DrawList& list) {
    constexpr std::int32_t PLAIN_SLOT = 7;
    constexpr std::int32_t PROMPT_SLOT = 6;
    constexpr std::int32_t OPAQUE = Fixed::ONE_RAW;
    constexpr std::int32_t HEALTH_GAP = 12;
    constexpr std::int32_t PROMPT_GAP = 50;  // over the tags of the worm beside it
    const std::int32_t half = sim::traits_of(vehicle.block.kind).height / 2;
    const auto label = [&](ObjectText which, std::string_view text, std::int32_t slot,
                           std::int32_t down) -> std::expected<void, ObjectDrawError> {
        const auto drawn = texts.render(which, {.text = text,
                                                .slot = slot,
                                                .background = vehicle.labels.background,
                                                .border = vehicle.labels.border,
                                                .alpha = OPAQUE});
        if (!drawn) {
            return std::unexpected(object_error(drawn.error()));
        }

        static_cast<void>(list.push(renderer::WorldImage{.key = renderer::SortKey{LABEL_KEY + vehicle.handle},
                                                         .x = vehicle.x,
                                                         .y = vehicle.y + Fixed::from_int(down),
                                                         .image = drawn->image,
                                                         .source_right = drawn->width,
                                                         .source_bottom = drawn->height,
                                                         .blit_flags = 0}));
        return {};
    };
    if (vehicle.drowned || vehicle.block.wrecked != 0) {
        return {};
    }

    if (labels_shown(vehicle.labels)) {
        const std::int32_t slot = sim::occupied(vehicle.block) ? ids::colour_entry(vehicle.colour) : PLAIN_SLOT;
        if (const auto health =
                label(ObjectText::VEHICLE_HEALTH, std::to_string(vehicle.block.health), slot, half + HEALTH_GAP);
            !health) {
            return health;
        }
    }

    if (!vehicle.climb_key.empty()) {
        return label(ObjectText::VEHICLE_PROMPT, "Press " + std::string(vehicle.climb_key), PROMPT_SLOT,
                     -half - PROMPT_GAP);
    }

    return {};
}

// Whether a worm of a player here has the turn and could climb in now.
bool taker_of(const sim::MatchState& match, sim::ObjectId id) {
    const auto plays_here = [&match](std::uint32_t team) {
        return std::ranges::any_of(match.objects, [&](const auto& node) {
            const auto* const found = std::get_if<sim::Team>(&node.kind);
            return found != nullptr && std::cmp_equal(found->block.team, team) &&
                   found->block.player == match.settings.local_player;
        });
    };
    return std::ranges::any_of(match.objects, [&](const auto& node) {
        const auto* const worm = std::get_if<sim::Worm>(&node.kind);
        return worm != nullptr && !node.removed && worm->block.has_turn != 0 && sim::may_climb_in(match, *worm) &&
               sim::vehicle_in_reach(match, *worm) == id && plays_here(worm->block.team);
    });
}

}  // namespace

VehicleScene vehicle_scene(const sim::MatchState& match, sim::ObjectId id, const sim::Vehicle& vehicle,
                           const sim::EntityBlock& drawn, const HudLook& look, const ObjectLabels& labels,
                           std::string_view climb_key) {
    constexpr std::int32_t MOVES = Fixed::ONE_RAW / 2;
    const sim::VehicleBlock& block = vehicle.block;
    const Fixed fall = vehicle.entity.block.speed_y;
    VehicleScene scene{.x = drawn.x,
                       .y = drawn.y - Fixed::from_int(sim::dance_hop(match)),
                       .handle = object_handle(match, block.handle_slot),
                       .block = block,
                       .airborne = block.afloat == 0 && (block.jumps != 0 || std::abs(fall.raw()) >= MOVES),
                       .rising = fall.raw() < 0,
                       .drowned = drawn.drowned != 0,
                       .frame = match.data.frame.frame,
                       .water_level = match.data.frame.water_level,
                       .dot_fill = hud_colour(look, HudColour::HIGHLIGHT),
                       .dot_outline = hud_colour(look, HudColour::TEXT_BORDER),
                       .labels = labels};
    if (const sim::Worm* const worm = sim::worm_in(match, block)) {
        scene.colour = worm->block.speech_bank;
        scene.aiming = worm->block.has_turn != 0 && worm->block.active != 0;
    }

    if (!climb_key.empty() && taker_of(match, id)) {
        scene.climb_key = climb_key;
    }

    return scene;
}

std::expected<void, ObjectDrawError> draw_vehicle(const VehicleScene& vehicle, ObjectPictures& texts,
                                                  renderer::DrawList& list) {
    switch (vehicle.block.kind) {
    case VehicleKind::TANK:
        draw_tank(vehicle, list);
        break;
    case VehicleKind::HELICOPTER:
        draw_helicopter(vehicle, list);
        break;
    case VehicleKind::MECH:
        draw_mech(vehicle, list);
        break;
    case VehicleKind::DRILL_BOAT:
        draw_drill_boat(vehicle, list);
        break;
    case VehicleKind::ROCKET_CAR:
        draw_rocket_car(vehicle, list);
        break;
    default:
        draw_mounted_gun(vehicle, list);
        break;
    }

    draw_parachute(vehicle, list);
    draw_burning(vehicle, list);
    draw_shots(vehicle, list);
    draw_aim(vehicle, list);
    return draw_labels(vehicle, texts, list);
}

}  // namespace wh::renderer::match_view
