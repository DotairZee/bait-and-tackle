// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/sky_drops.hh>

#include <manager/turn.hh>
#include <match/camera.hh>
#include <match/countdowns.hh>
#include <match/draws.hh>
#include <match/registry.hh>
#include <objects/crate.hh>
#include <objects/oil_drum.hh>
#include <weapons/flare.hh>
#include <weapons/projectile.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>
#include <weapons/weapon_settings.hh>
#include <world/collision.hh>
#include <world/entity_sound.hh>
#include <world/explosions.hh>
#include <world/line.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/angle.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/crate.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

namespace wh::sim {

namespace {

using math::Fixed;

constexpr std::int32_t HELD_PHYSICS_FRAMES = 12;
constexpr std::int32_t FULL_PUSH = 100;
constexpr std::int32_t MS_A_TURN = 1000;
// The room an oil drum takes, in pixels.
constexpr std::int32_t DRUM_HALF_WIDTH = 12;
constexpr std::int32_t DRUM_HALF_HEIGHT = 18;
// A cow's moo is heard as the shots' own sounds are.
constexpr std::int32_t MOO_PRIORITY = 5;
// The rocket comes from this far above the map.
constexpr std::int32_t ROCKET_ABOVE = 300;
// What the strike's crates may hold: Clan Wars' twenty, each once at most.
constexpr std::array STRIKE_GOODS{
    Weapon::HOMING_MISSILE, Weapon::CLUSTER_BOMB,    Weapon::SHOTGUN,       Weapon::UZI,           Weapon::FIRE_PUNCH,
    Weapon::BLOW_TORCH,     Weapon::BASEBALL_BAT,    Weapon::PETROL_BOMB,   Weapon::SENTRY_GUN,    Weapon::MINE,
    Weapon::SKUNK,          Weapon::MOLE_BOMB,       Weapon::ELECTROMAGNET, Weapon::NINJA_ROPE,    Weapon::GIRDER,
    Weapon::TELEPORT,       Weapon::PNEUMATIC_DRILL, Weapon::PARACHUTE,     Weapon::FLAME_THROWER, Weapon::GAS_PUMP,
};

ObjectId launcher(const MatchState& match) { return find_registered(match.objects, 0, RegistryKind::LAUNCHER); }

// It holds still, out of the way, while the match looks at its target.
void hold_still(Projectile& projectile, MatchDelivery& delivery) {
    EntityBlock& entity = projectile.entity.block;
    entity.speed_x = {};
    entity.speed_y = {};
    entity.settle_hold = 1;
    hold_physics(delivery.context(), HELD_PHYSICS_FRAMES);
    set_focus(delivery.context(), projectile.block.launch.target_x, projectile.block.launch.target_y);
}

// How far above the target there is room for the monkey's drum all the way down
// to it: MONKEY_DRUM_LIFT, or less below land.
std::int32_t room_for_drum(const MatchState& match, const LaunchParams& launch) {
    const std::int32_t x = launch.target_x.whole();
    const std::int32_t y = launch.target_y.whole();
    for (std::int32_t lift = 0; lift < MONKEY_DRUM_LIFT; ++lift) {
        const std::int32_t top = y - lift - 1 - DRUM_HALF_HEIGHT;
        for (std::int32_t across = -DRUM_HALF_WIDTH; across <= DRUM_HALF_WIDTH; ++across) {
            if (landscape_solid(match, x + across, top)) {
                return lift;
            }
        }
    }

    return MONKEY_DRUM_LIFT;
}

// The way the worm that called it faces.
std::int32_t facing_of_caller(const MatchState& match, const LaunchParams& launch) {
    const ObjectId id = find_worm(match.objects, launch.team, launch.worm);
    return id != NO_OBJECT ? match.objects.get<Worm>(id).block.facing : 1;
}

}  // namespace

std::int32_t boggy_sway(const ProjectileBlock& block) {
    const std::int32_t turned = (block.dig_time % BOGGY_SWING_FRAMES) * 0x10000 / BOGGY_SWING_FRAMES;
    const std::int32_t sine = math::sine(math::Angle{static_cast<std::uint16_t>(turned)}).raw();
    return math::wrapping_mul(sine, BOGGY_SWAY) / Fixed::ONE_RAW;
}

bool boggy_frame(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    if (block.dig_time == 0) {
        queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::ROTOR);
    }

    hold_still(projectile, delivery);
    ++block.dig_time;
    if (block.dig_frames == 0) {
        if (block.dig_time >= BOGGY_WAITS_FRAMES) {
            throw_from_rope(projectile);
        }

        return true;
    }

    if (--block.dig_frames > 0) {
        return true;
    }

    explode(delivery, block.dig_x, block.dig_y, FULL_PUSH, BOGGY_BLAST, 1, block.launch.team);
    return false;
}

void throw_from_rope(Projectile& projectile) {
    ProjectileBlock& block = projectile.block;
    if (block.dig_frames != 0) {
        return;
    }

    block.dig_frames = BOGGY_FALL_FRAMES;
    block.dig_x = block.launch.target_x + Fixed::from_int(boggy_sway(block));
    block.dig_y = block.launch.target_y;
}

bool monkey_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    if (block.dig_time == 0) {
        queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::MONKEY_SCREECH);
        block.dig_x = block.launch.target_x;
        block.dig_y = block.launch.target_y - Fixed::from_int(room_for_drum(match, block.launch));
    }

    hold_still(projectile, delivery);
    if (++block.dig_time == MONKEY_ARRIVES_FRAMES) {
        // From there it falls.
        construct_oil_drum(match, launcher(match), block.dig_x, block.dig_y, block.dig_y == block.launch.target_y);
    }

    return block.dig_time < MONKEY_FRAMES;
}

bool crate_strike_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const LaunchParams& launch = projectile.block.launch;
    hold_still(projectile, delivery);
    std::vector<Weapon> goods(STRIKE_GOODS.begin(), STRIKE_GOODS.end());
    for (std::int32_t index = 0; index < STRIKE_CRATES; ++index) {
        const auto drawn = goods.begin() + static_cast<std::ptrdiff_t>((draw_match_random(match) & 0xFFFFU) %
                                                                       static_cast<std::uint32_t>(goods.size()));
        const std::int32_t aside = (index - (STRIKE_CRATES / 2)) * STRIKE_CRATE_GAP;
        const ComesIn from =
            comes_in_at(match, math::wrapping_add(launch.target_x.whole(), aside), launch.target_y.whole());
        CrateContents contents{};
        contents.kind = CrateKind::WEAPON;
        contents.weapon = *drawn;
        contents.amount = 1;
        contents.drop_x = from.x;
        contents.drop_y = from.y;
        goods.erase(drawn);
        spawn_crate(delivery, contents, from.y < Fixed{} ? CrateEntry::PARACHUTE : CrateEntry::DROPPED);
    }

    return false;
}

bool blitz_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    if (block.dig_time == 0) {
        block.direction = facing_of_caller(match, block.launch);
        block.dig_frames = BLITZ_COWS;
        entity.collides_with = 0;
        queue_bt_sound(delivery, entity, ids::BtSound::ROTOR);
    }

    hold_still(projectile, delivery);
    const std::int32_t along = (block.dig_time * BLITZ_SPEED) - BLITZ_RUN_UP;
    ++block.dig_time;
    block.surfaced = std::max(block.surfaced - 1, 0);
    static_cast<void>(move_to(match, delivery.self(),
                              block.launch.target_x + Fixed::from_int(math::wrapping_mul(block.direction, along)),
                              std::max(entity.y, block.launch.target_y - Fixed::from_int(BLITZ_LIFT))));
    return along < BLITZ_RUN_UP && block.dig_frames > 0;
}

void drop_cow(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    if (block.dig_time == 0 || block.dig_frames == 0 || block.surfaced != 0) {
        return;
    }

    --block.dig_frames;
    block.surfaced = BLITZ_GAP_FRAMES;
    queue_sound_at(delivery, projectile.entity.block, ids::EffectSample::COW_MOO, MOO_PRIORITY);
    ShotSet cow{};
    cow.shape = block.shape;
    cow.first_shot = block.second_shot;
    LaunchParams launch = block.launch;
    launch.x = projectile.entity.block.x;
    launch.y = projectile.entity.block.y;
    launch.speed_x = Fixed::from_raw(block.direction);
    launch.speed_y = {};
    drop_projectile(delivery, launcher(delivery.context()), cow, launch);
}

void cow_frame(Projectile& projectile) {
    if (++projectile.block.dig_time != COW_GLIDE_FRAMES) {
        return;
    }

    projectile.entity.block.speed_x = {};
    projectile.entity.block.wind_scale = {};
}

void set_rocket(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    const std::int32_t turns = std::clamp(block.launch.fuse_ms / MS_A_TURN, 1, ROCKET_MOST_TURNS);
    block.heading = math::wrapping_add(turn_number(delivery.context()), turns);
    projectile.entity.block.collides_with = 0;
    projectile.entity.block.settle_hold = 1;
    stay_as(projectile, Flight::ROCKET_WAITING, delivery);
}

std::int32_t rocket_turns_left(const MatchState& match, const ProjectileBlock& block) {
    const std::int32_t left = math::wrapping_add(math::wrapping_sub(block.heading, turn_number(match)), 1);
    return std::clamp(left, 0, ROCKET_MOST_TURNS);
}

bool rocket_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const ProjectileBlock& block = projectile.block;
    projectile.entity.block.speed_x = {};
    projectile.entity.block.speed_y = {};
    projectile.entity.block.settle_hold = 1;
    if (!between_turns(match) || math::wrapping_sub(coming_turn(match), block.heading) <= 0) {
        return true;
    }

    keep_physics_running(match);
    ShotSet rocket{};
    rocket.shape = block.shape;
    rocket.first_shot = block.second_shot;
    rocket.fragments = block.fragments;
    // Its team heard it was gone when it was set; it falls for no one.
    LaunchParams launch = block.launch;
    launch.x = block.launch.target_x;
    launch.y = Fixed::from_int(-ROCKET_ABOVE);
    launch.speed_x = {};
    launch.speed_y = {};
    drop_projectile(delivery, launcher(match), rocket, launch);
    return false;
}

}  // namespace wh::sim
