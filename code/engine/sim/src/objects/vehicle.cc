// SPDX-License-Identifier: GPL-3.0-or-later
#include <objects/vehicle.hh>

#include <manager/turn.hh>
#include <match/bubbles.hh>
#include <match/camera.hh>
#include <match/draws.hh>
#include <match/handles.hh>
#include <match/registry.hh>
#include <match/send.hh>
#include <objects/fire.hh>
#include <objects/vehicle_effects.hh>
#include <weapons/gunfire.hh>
#include <weapons/projectile.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/weapon_settings.hh>
#include <world/collision.hh>
#include <world/crater.hh>
#include <world/entities.hh>
#include <world/entity_sound.hh>
#include <world/explosions.hh>
#include <world/line.hh>
#include <world/physics.hh>
#include <worms/worm.hh>
#include <worms/worm_actions.hh>
#include <worms/worm_riding.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/math/angle.hh>
#include <wh/math/distance.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/events/land_edit.hh>
#include <wh/sim/events/sound.hh>
#include <wh/sim/messages/blast_message.hh>
#include <wh/sim/messages/payload.hh>
#include <wh/sim/messages/push.hh>

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace wh::sim {

namespace {

using math::Fixed;
using math::wrapping_abs;

constexpr std::int32_t PIXEL = Fixed::ONE_RAW;
constexpr std::uint32_t WATER_BIT = layer_bit(Layer::WATER);
constexpr std::uint32_t LAND_BIT = layer_bit(Layer::LANDSCAPE);

// The fastest it is knocked along the ground.
constexpr std::int32_t FASTEST_KNOCKED = 6 * PIXEL;
constexpr std::int32_t CHUTE_SPEED = PIXEL * 12 / 10;
constexpr std::int32_t LEAST_BOUNCE = 0x2000;
// Coming down faster it kicks up dust.
constexpr std::int32_t HARD_LANDING = 3 * PIXEL;

// The Helicopter flown: what it keeps of its speed, how high it may go, what
// its rotor pushes it with at most, sideways and up or down, and how fast that
// builds up and dies away. It banks with the push across.
constexpr std::int32_t FLOWN_DRAG = PIXEL * 96 / 100;
constexpr std::int32_t BOUNCE_ACROSS = PIXEL * 7 / 10;
constexpr std::int32_t BOUNCE_UP = PIXEL * 5 / 10;
constexpr std::int32_t HIGHEST_FLIGHT = -200;

struct Thrust {
    std::int32_t most = 0;
    std::int32_t builds = 0;
    std::int32_t fades = 0;
};

constexpr Thrust THRUST_ACROSS{.most = PIXEL * 423 / 1000, .builds = PIXEL * 14 / 1000, .fades = PIXEL * 5 / 1000};
constexpr Thrust THRUST_UP{.most = PIXEL * 452 / 1000, .builds = PIXEL * 25 / 1000, .fades = PIXEL * 7 / 1000};
constexpr std::int32_t THRUST_LANDED = PIXEL * 17 / 1000;
constexpr std::int32_t REBOUND_PERCENT = 35;
constexpr std::int32_t STEEPEST_BANK = 0x1C71;
constexpr std::int32_t BANK_STEP = 0x180;
// The Mech's jets let it down no faster.
constexpr std::int32_t GLIDE_SPEED = PIXEL * 9 / 10;

constexpr std::int32_t AIM_STEP = 0x2C0;
constexpr std::int32_t LEVEL = 0x8000;
constexpr std::int32_t LOWEST_AIM = 0x800;
constexpr std::int32_t HIGHEST_AIM = 0xF800;
constexpr std::int32_t STRAIGHT_UP = 0x10000;

// The Drillboat floats this deep in the water, and comes up so fast.
constexpr std::int32_t DRAUGHT = 3;
constexpr std::int32_t FASTEST_RISE = 2 * PIXEL;
constexpr std::int32_t WATER_SPEED = PIXEL * 192 / 100;
constexpr std::int32_t WATER_ACCELERATION = PIXEL * 51 / 1000;
constexpr std::int32_t WATER_BRAKING = PIXEL * 77 / 1000;

// Its health gone, it burns so long before it blows up.
constexpr std::int32_t BURNING_FRAMES = 150;
constexpr std::int32_t WRECK_BLAST = 40;
constexpr std::int32_t FULL_PUSH = 100;
constexpr std::int32_t RIDER_SHARE = 2;  // a worm inside takes half
constexpr std::int32_t HUNDRED = 100;

constexpr std::int32_t FLASH_FRAMES = 4;
constexpr std::int32_t HELD_FRAMES = 12;

constexpr std::int32_t ENGINE_PRIORITY = 4;
constexpr std::int32_t IDLING = PIXEL * 35 / 100;
constexpr std::int32_t WORKING = PIXEL * 85 / 100;
// The Mech puts a foot down every so many pixels.
constexpr std::int32_t STRIDE = 36 * PIXEL;

// The Tank's shells go in pairs: the frames inside a pair and between two.
constexpr std::int32_t TANK_SHELLS = 6;
constexpr std::int32_t SHELL_WAIT = 15;
constexpr std::int32_t PAIR_WAIT = 75;
constexpr std::int32_t SHELL_SPEED = 15;
constexpr std::int32_t MORTAR_BOMBS = 3;
constexpr std::int32_t BOMB_WAIT = 125;
constexpr std::int32_t BOMB_SPEED = 13;

// The guns that fire on by themselves: their shots, the frames from one to the
// next and how far each strays either way, in degrees.
struct Burst {
    std::int32_t shots = 0;
    std::int32_t wait = 0;
    std::int32_t strays = 0;
};

constexpr Burst HELICOPTER_BURST{.shots = 50, .wait = 5, .strays = 13};
constexpr Burst MACHINE_GUN_BURST{.shots = 50, .wait = 4, .strays = 3};
constexpr Burst FLAME_BURST{.shots = 60, .wait = 4, .strays = 0};
constexpr std::int32_t FLAME_SPEED = 20;
// The Sniper Rifle's damage is drawn for each bullet.
constexpr std::int32_t LEAST_SNIPED = 20;
constexpr std::int32_t MOST_SNIPED = 60;

// The Dubstep Gun's tune: after a moment's quiet four bars of 32 steps, a beat
// at each x. A beat goes straight along the barrel until land stops it.
constexpr std::int32_t TUNE_STARTS = 50;
constexpr std::int32_t STEP_FRAMES = 5;
constexpr std::array<std::string_view, 4> TUNE{
    "x..x..x.x..xx...x..x..x.x.xxxxx.",
    "x..x..x.x..xx...xx.xx.x.x.x.xxx.",
    "x.xx..x.x.xxx...x..x..x.xxxxxxx.",
    "xx.xx.x.xx.xx.x.x.x.x.xxxxxxxxxx",
};
constexpr std::int32_t BEAT_STRAYS = 1;
constexpr std::int32_t FARTHEST_BEAT = 2000;
constexpr std::int32_t BEAT_FLASH = 12;

// The Mech's fists come down at a frame of the slam and it straightens up by
// another; how far ahead they land, and the blast.
constexpr std::int32_t SLAM_LANDS = 14;
constexpr std::int32_t SLAM_FRAMES = 24;
constexpr std::int32_t POUND_RISES = 14;
constexpr std::int32_t POUND_SPEED = 9 * PIXEL;
constexpr std::int32_t LONGEST_POUND = 250;
constexpr std::int32_t SLAM_BLAST = 50;

constexpr std::int32_t DRILL_FRAMES = 350;
constexpr std::int32_t DRILL_SPEED_PERCENT = 70;
constexpr std::int32_t DRILL_DAMAGE = 30;
constexpr std::int32_t DRILL_AGAIN = 50;
constexpr std::int32_t DRILL_HITS = 30;
constexpr std::int32_t DRILL_PUSH = 4 * PIXEL;
constexpr std::int32_t DRILL_LIFT = 3 * PIXEL;
// It bores as steeply up and down, and turns and tilts so fast.
constexpr std::int32_t STEEPEST_UP = -0x2000;
constexpr std::int32_t STEEPEST_DOWN = 0x238E;
constexpr std::int32_t HEADING_STEP = 0x140;
constexpr std::int32_t TILT_STEP = 0x200;
// Its tunnel is a row of discs a little rounder than the boat, along its
// heading from its middle; one that would meet no land but what the boat
// stands on is not cut.
constexpr std::int32_t BORE_EVERY = 3;
constexpr std::int32_t BORE_RADIUS = 24;
constexpr std::int32_t BORE_MEETS = 20;
constexpr std::array<std::int32_t, 3> BORES_AHEAD{0, 20, 40};
// Past its last cut the land still holds it so many frames.
constexpr std::int32_t HELD_BY_LAND = 6;

// The Rocket Car shoots straight up, striking what is about it, and hangs there
// while it turns over.
constexpr std::int32_t BOOST_FRAMES = 10;
constexpr std::int32_t BOOST_SPEED = PIXEL * 144 / 10;
constexpr std::int32_t FLIP_DAMAGE = 45;
constexpr std::int32_t FLIP_HITS_ACROSS = 48;
constexpr std::int32_t FLIP_HITS_UP = 36;
constexpr std::int32_t FLIP_PUSH = 8 * PIXEL;
constexpr std::int32_t FLIP_LIFT = 8 * PIXEL;

// What its drill and its body strike.
constexpr std::uint32_t STRUCK_LAYERS =
    layer_bit(Layer::STANDING_WORMS) | layer_bit(Layer::MOVING_WORMS) | layer_bit(Layer::JUMPING_WORMS) |
    layer_bit(Layer::SWINGING_WORMS) | layer_bit(Layer::FLOATING_WORMS) | layer_bit(Layer::SWIMMING_WORMS) |
    layer_bit(Layer::MINES) | layer_bit(Layer::CRATES) | layer_bit(Layer::OIL_DRUMS) | layer_bit(Layer::VEHICLES);

Fixed scaled(Fixed value, std::int32_t times) { return Fixed::from_raw(math::wrapping_mul(value.raw(), times)); }

ObjectId rider_id(const MatchState& match, const VehicleBlock& block) {
    return occupied(block) ? find_registered(match.objects, block.worm + 16 * block.team, RegistryKind::WORM)
                           : NO_OBJECT;
}

Worm* rider(MatchState& match, const VehicleBlock& block) {
    const ObjectId id = rider_id(match, block);
    return id == NO_OBJECT ? nullptr : &match.objects.get<Worm>(id);
}

// `act` on its worm, as a message from the vehicle would have it.
template <std::invocable<Worm&, MatchDelivery&> Act>
void with_rider(const Vehicle& vehicle, MatchDelivery& delivery, Act act) {
    const ObjectId id = rider_id(delivery.context(), vehicle.block);
    if (id == NO_OBJECT) {
        return;
    }

    delivery.call(id, [&act](auto& object, MatchDelivery& own) {
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
            act(object, own);
        }
    });
}

// Its worm has the turn and may use it.
bool driven(MatchState& match, const VehicleBlock& block) {
    const Worm* const worm = rider(match, block);
    return worm != nullptr && worm->block.has_turn != 0 && worm->block.active != 0 && block.wrecked == 0;
}

// A loop of its own in one of its slots, louder or quieter; silent it stops.
void hold_loop(const Vehicle& vehicle, ids::BtSound sound, std::int32_t volume, ProjectileSound field,
               MatchDelivery& delivery) {
    delivery.emit(SoundHeld{.sound = ids::bt_effect(sound),
                            .loop = true,
                            .priority = ENGINE_PRIORITY,
                            .volume = Fixed::from_raw(volume),
                            .source = heard_from(delivery.self(), vehicle.entity.block),
                            .slot = projectile_slot(delivery.self(), field)});
}

ids::BtSound engine_of(VehicleKind kind) {
    switch (kind) {
    case VehicleKind::TANK:
        return ids::BtSound::TANK_ENGINE;
    case VehicleKind::HELICOPTER:
        return ids::BtSound::HELICOPTER_FLY;
    case VehicleKind::MECH:
        return ids::BtSound::MECH_JETS;
    case VehicleKind::DRILL_BOAT:
        return ids::BtSound::BOAT_ENGINE;
    default:
        return ids::BtSound::CAR_ENGINE;
    }
}

// Its engine runs while its worm may drive it; the Mech has only its jets.
std::int32_t engine_volume(const VehicleBlock& block, bool keys) {
    if (!keys || mounted_gun(block.kind)) {
        return 0;
    }

    if (block.kind == VehicleKind::MECH) {
        return block.lifting != 0 ? WORKING : 0;
    }

    return block.drive != 0 || block.lifting != 0 || block.steer != 0 ? WORKING : IDLING;
}

void run_engine(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    const std::int32_t volume = engine_volume(block, driven(delivery.context(), block));
    if (volume != 0 || block.humming != 0) {
        hold_loop(vehicle, engine_of(block.kind), volume, ProjectileSound::FLIGHT, delivery);
    }

    block.humming = volume != 0 ? 1 : 0;
}

void silence(MatchDelivery& delivery) {
    stop_flight_sound(delivery);
    stop_digging_sound(delivery);
}

void leave_empty(VehicleBlock& block) {
    block.team = 0;
    block.worm = 0;
    block.steer = 0;
    block.lift = 0;
    block.lifting = 0;
}

void take_apart(Vehicle& vehicle, MatchDelivery& delivery) {
    silence(delivery);
    release_handle(delivery.context(), vehicle.block.handle_slot);
    destroy_entity(delivery, delivery.self());
}

// Whatever it is in the middle of is over, and its worm's attack with it.
void finish_action(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    if (block.action == VehicleAction::DRILL) {
        stop_digging_sound(delivery);
    }

    block.action = VehicleAction::NONE;
    block.action_frames = 0;
    block.shots_left = 0;
    block.gun_wait = 0;
    block.boring = 0;
    const VehicleKind kind = block.kind;
    with_rider(vehicle, delivery, [kind](Worm& worm, MatchDelivery& own) { end_mounted_shot(worm, kind, own); });
}

// A worm knocked off its gun, dead or gone from the match leaves it empty.
void look_after_rider(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    if (!occupied(block)) {
        return;
    }

    const Worm* const worm = rider(delivery.context(), block);
    if (worm != nullptr && state_of(*worm) == WormState::RIDING) {
        return;
    }

    if (block.action != VehicleAction::NONE) {
        finish_action(vehicle, delivery);
    }

    leave_empty(block);
}

void seat_rider(const Vehicle& vehicle, MatchState& match) {
    Worm* const worm = rider(match, vehicle.block);
    if (worm == nullptr) {
        return;
    }

    const VehiclePoint seat = vehicle_seat(vehicle);
    EntityBlock& entity = worm->entity.block;
    entity.x = seat.x;
    entity.y = seat.y;
    entity.speed_x = {};
    entity.speed_y = {};
    worm->block.facing = vehicle.block.facing;
}

void throw_rider_out(Vehicle& vehicle, MatchDelivery& delivery) {
    if (!occupied(vehicle.block)) {
        return;
    }

    if (vehicle.block.action != VehicleAction::NONE) {
        finish_action(vehicle, delivery);
    }

    seat_rider(vehicle, delivery.context());
    with_rider(vehicle, delivery, [](Worm& worm, MatchDelivery& own) { throw_out(worm, own); });
    leave_empty(vehicle.block);
}

// Its health is gone: out goes its worm, and it burns until it blows up.
void wreck(Vehicle& vehicle, std::int32_t team, MatchDelivery& delivery) {
    vehicle.block.wrecked = BURNING_FRAMES;
    vehicle.block.wrecked_by = team;
    vehicle.block.health = 0;
    throw_rider_out(vehicle, delivery);
}

void blow_up(Vehicle& vehicle, MatchDelivery& delivery) {
    const EntityBlock& entity = vehicle.entity.block;
    vehicle.block.own_blast = 1;
    explode(delivery, entity.x, entity.y, FULL_PUSH, WRECK_BLAST, 0, vehicle.block.wrecked_by);
    take_apart(vehicle, delivery);
}

// It loses the health, and a worm inside half as much. A worm at a gun stands
// in the open and takes its own hits.
void take_damage(Vehicle& vehicle, std::int32_t hit, std::int32_t team, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    if (hit <= 0 || block.wrecked != 0) {
        return;
    }

    const auto multiplier = static_cast<std::int32_t>(delivery.context().data.frame.movement_speed);
    if (!mounted_gun(block.kind)) {
        with_rider(vehicle, delivery, [hit, multiplier](Worm& worm, MatchDelivery& own) {
            spend_health(worm, mounted_hit(own.context(), worm.block, (hit + 1) / RIDER_SHARE), false, multiplier, own);
        });
    }

    block.health = std::max(math::wrapping_sub(block.health, math::wrapping_mul(hit, multiplier)), 0);
    if (block.health == 0) {
        wreck(vehicle, team, delivery);
    }
}

void hit_by_explosion(Vehicle& vehicle, const Message& message, MatchDelivery& delivery) {
    if (vehicle.block.own_blast != 0) {
        return;
    }

    auto blast = decode<Explosion>(message);
    const std::int32_t team = blast.team;
    clear_reports_for_the_rest(message, delivery.context());
    blast.reports = 0;
    const Payload words = encode(blast);
    receive_as_entity(vehicle.entity,
                      Message{.id = message.id, .sender = message.sender, .payload = words, .size = message.size},
                      delivery);
    const std::int32_t hit = std::exchange(vehicle.entity.block.impulse_total, 0);
    take_damage(vehicle, hit, team, delivery);
}

void hit_by_push(Vehicle& vehicle, const Message& message, MatchDelivery& delivery) {
    if (vehicle.block.own_blast != 0) {
        return;
    }

    const Push push = decode<Push>(message);
    std::int32_t damage = push.damage;
    if (push.kind == PushKind::AXE) {
        // An axe takes a share of what it strikes, but for the Chainsaw.
        damage = (damage & FLAT_DAMAGE) != 0 ? damage & ~FLAT_DAMAGE
                                             : math::wrapping_mul(vehicle.block.health, damage) / HUNDRED;
    }

    if (push.kind != PushKind::FIRE) {
        impulse(delivery, delivery.self(), push.dx, push.dy, 0);
        vehicle.entity.block.resting = std::min(vehicle.entity.block.resting, 0);
    }

    take_damage(vehicle, damage, push.team, delivery);
}

bool on_ground(const Vehicle& vehicle, MatchDelivery& delivery) {
    const EntityBlock& entity = vehicle.entity.block;
    return entity.speed_y.raw() >= 0 &&
           find_collision_at(delivery.context(), delivery.self(), entity.x, entity.y + Fixed::from_int(1)) != NO_OBJECT;
}

std::int32_t toward(std::int32_t value, std::int32_t target, std::int32_t step) {
    return value < target ? std::min(value + step, target) : std::max(value - step, target);
}

// A step of one pixel along the land or the water. Whether it goes on.
bool roll_a_pixel(Vehicle& vehicle, std::int32_t way, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    EntityBlock& entity = vehicle.entity.block;
    VehicleBlock& block = vehicle.block;
    // A knocked gun slides a little over bumps too.
    const std::int32_t climb = std::max(traits_of(block.kind).climb, 2);
    Fixed x = entity.x;
    Fixed y = entity.y;
    const Slide slid = slide_x(match, delivery.self(), Fixed::from_int(way), x, y, climb);
    if (block.afloat != 0 && slid == Slide::FALLING) {
        y = entity.y;
    }

    if (slid == Slide::BLOCKED || !move_to(match, delivery.self(), x, y)) {
        block.drive = 0;
        block.drive_left = 0;
        return false;
    }

    const std::int32_t before = block.rolled;
    block.rolled = math::wrapping_add(block.rolled, way * PIXEL * block.facing);
    if (block.kind == VehicleKind::MECH && before / STRIDE != block.rolled / STRIDE) {
        queue_bt_sound(delivery, entity, ids::BtSound::MECH_STEP);
    }

    if (slid == Slide::FALLING && block.afloat == 0) {
        // Off an edge at the speed it had.
        entity.speed_x = Fixed::from_raw(block.drive);
        entity.resting = 0;
        block.drive_left = 0;
        return false;
    }

    return true;
}

void roll_along(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    block.drive_left = math::wrapping_add(block.drive_left, block.drive);
    while (wrapping_abs(block.drive_left) >= PIXEL) {
        const std::int32_t way = block.drive_left > 0 ? 1 : -1;
        block.drive_left -= way * PIXEL;
        if (!roll_a_pixel(vehicle, way, delivery)) {
            return;
        }
    }
}

// The first ground in the column at x from `top` down to `bottom`, or `bottom`.
std::int32_t ground_in(const MatchState& match, std::int32_t x, std::int32_t top, std::int32_t bottom) {
    std::int32_t y = top;
    while (y < bottom && !landscape_solid(match, x, y)) {
        ++y;
    }

    return y;
}

bool in_tunnel(const Vehicle& vehicle) { return vehicle.entity.block.shape == BORING_SHAPE; }

// It comes to lean along the ground on either side of its middle, and stands
// on it there; off the ground it comes upright. In its tunnel the Drillboat
// leans about its middle, which is as far from the tunnel's floor however steep
// that is.
void lean(Vehicle& vehicle, bool grounded, const MatchState& match) {
    constexpr std::int32_t STEP = 0x140;
    constexpr std::int32_t STEEPEST = 0x1800;
    constexpr std::int32_t DEEPEST = 16;
    VehicleBlock& block = vehicle.block;
    const VehicleTraits& traits = traits_of(block.kind);
    std::int32_t slope = 0;
    std::int32_t sag = 0;
    if (traits.leans_over != 0 && grounded && block.afloat == 0) {
        const std::int32_t x = vehicle.entity.block.x.whole();
        const std::int32_t foot = vehicle.entity.block.y.whole() + traits.height / 2;
        const std::int32_t over = traits.leans_over;
        const std::int32_t deep = in_tunnel(vehicle) ? over * 3 / 2 : over;
        const std::int32_t steepest = in_tunnel(vehicle) ? STEEPEST_DOWN : STEEPEST;
        // An edge it hangs over is no slope.
        const auto ground_at = [&](std::int32_t at) {
            const std::int32_t ground = ground_in(match, at, foot - deep, foot + deep);
            return ground == foot + deep ? foot : ground;
        };
        const std::int32_t left = ground_at(x - over);
        const std::int32_t right = ground_at(x + over);
        const math::Angle angle = math::atan2(Fixed::from_int(right - left), Fixed::from_int(2 * over));
        slope = std::clamp(std::int32_t{static_cast<std::int16_t>(angle.units)}, -steepest, steepest);
        sag = std::clamp(std::min((left + right) / 2, ground_at(x)) - foot, 0, DEEPEST);
    }

    if (block.boring != 0) {
        slope = block.facing * block.heading;
    }

    block.lean = toward(block.lean, slope, block.boring != 0 ? TILT_STEP : STEP);
    block.sag = toward(block.sag, in_tunnel(vehicle) ? 0 : sag, 1);
    block.raised = toward(block.raised, in_tunnel(vehicle) ? traits.height / 2 : 0, 1);
}

// The Drillboat is held up at the surface.
void float_boat(Vehicle& vehicle, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    EntityBlock& entity = vehicle.entity.block;
    const std::int32_t afloat_at = match.data.frame.water_level - traits_of(vehicle.block.kind).height / 2 + DRAUGHT;
    vehicle.block.afloat = 0;
    if (entity.y.whole() < afloat_at) {
        return;
    }

    vehicle.block.afloat = 1;
    if (entity.speed_y.raw() > 0) {
        entity.speed_y = {};
    }

    const std::int32_t up = std::min(entity.y.raw() - Fixed::from_int(afloat_at).raw(), FASTEST_RISE);
    if (up > 0) {
        static_cast<void>(move_to(match, delivery.self(), entity.x, entity.y - Fixed::from_raw(up)));
    }
}

// Its rotor's push along one axis as its stick asks, `way` -1, 0 or 1.
std::int32_t throttled(std::int32_t thrust, std::int32_t way, const Thrust& limits) {
    return way == 0 ? toward(thrust, 0, limits.fades) : toward(thrust, way * limits.most, limits.builds);
}

// What it flies into turns its push round.
void rebound(Vehicle& vehicle, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const EntityBlock& entity = vehicle.entity.block;
    VehicleBlock& block = vehicle.block;
    if (block.thrust_x != 0) {
        const std::int32_t way = block.thrust_x > 0 ? 1 : -1;
        if (find_collision_at(match, delivery.self(), entity.x + Fixed::from_int(way), entity.y) != NO_OBJECT) {
            block.thrust_x = -block.thrust_x / HUNDRED * REBOUND_PERCENT;
            throw_sparks(vehicle, way, delivery);
        }
    }

    if (block.thrust_y > 0 &&
        find_collision_at(match, delivery.self(), entity.x, entity.y - Fixed::from_int(1)) != NO_OBJECT) {
        block.thrust_y = -block.thrust_y / HUNDRED * REBOUND_PERCENT;
    }
}

void fly_helicopter(Vehicle& vehicle, bool flown, bool grounded, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    EntityBlock& entity = vehicle.entity.block;
    VehicleBlock& block = vehicle.block;
    const VehicleTraits& traits = traits_of(block.kind);
    entity.speed_scale = Fixed::from_raw(FLOWN_DRAG);
    block.lifting = flown ? 1 : 0;
    block.thrust_x = throttled(block.thrust_x, block.steer, THRUST_ACROSS);
    block.thrust_y = throttled(block.thrust_y, block.lift, THRUST_UP);
    rebound(vehicle, delivery);
    const std::int32_t edge = math::wrapping_mul(match.setup.map_width, PIXEL);
    if ((entity.x.raw() < 0 && block.thrust_x < 0) || (entity.x.raw() > edge && block.thrust_x > 0)) {
        block.thrust_x = 0;
        entity.speed_x = {};
    }

    if (entity.y.whole() < HIGHEST_FLIGHT) {
        block.thrust_y = std::min(block.thrust_y, 0);
    }

    // On the ground its skids hold it until its rotor carries it.
    const std::int32_t weight = (Fixed::from_raw(traits.gravity) * Fixed::from_raw(match.world.water.gravity)).raw();
    if (grounded && block.thrust_y <= weight) {
        block.thrust_x = toward(block.thrust_x, 0, THRUST_LANDED);
        block.thrust_y = std::max(block.thrust_y, 0);
        block.lean = toward(block.lean, 0, BANK_STEP);
        return;
    }

    entity.speed_x =
        Fixed::from_raw(std::clamp(entity.speed_x.raw() + block.thrust_x, -traits.top_speed, traits.top_speed));
    entity.speed_y =
        Fixed::from_raw(std::clamp(entity.speed_y.raw() - block.thrust_y, -traits.top_speed, traits.top_speed));
    entity.resting = 0;
    block.lean = toward(block.lean, block.thrust_x * (STEEPEST_BANK / 16) / (THRUST_ACROSS.most / 16), BANK_STEP);
}

// Up and Down turn the guns that turn. The Tank's stays above its hull.
void aim_gun(VehicleBlock& block) {
    if (block.lift == 0 || !(mounted_gun(block.kind) || block.kind == VehicleKind::TANK)) {
        return;
    }

    const bool tank = block.kind == VehicleKind::TANK;
    block.aim =
        std::clamp(block.aim + block.lift * AIM_STEP, tank ? LEVEL : LOWEST_AIM, tank ? STRAIGHT_UP : HIGHEST_AIM);
}

// Whether the boring disc at pixel (x, y) would meet more land than the boat
// stands on.
bool bore_meets_land(const MatchState& match, std::int32_t x, std::int32_t y) {
    for (std::int32_t row = -BORE_MEETS; row <= BORE_MEETS; ++row) {
        const std::int32_t half = half_width(BORE_MEETS, wrapping_abs(row));
        for (std::int32_t across = 1 - half; across < half; ++across) {
            if (landscape_solid(match, x + across, y + row)) {
                return true;
            }
        }
    }

    return false;
}

// Which way the Drillboat bores, a unit vector.
VehicleAim bore_way(const VehicleBlock& block) {
    const math::Angle heading{static_cast<std::uint16_t>(block.heading)};
    return {.dx = scaled(math::cosine(heading), block.facing), .dy = math::sine(heading)};
}

// Where land is in its way it cuts its tunnel through, and the land holds it.
void bore(Vehicle& vehicle, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const EntityBlock& entity = vehicle.entity.block;
    const VehicleAim way = bore_way(vehicle.block);
    const auto at = [&](std::int32_t ahead) {
        return VehiclePoint{.x = entity.x + scaled(way.dx, ahead), .y = entity.y + scaled(way.dy, ahead)};
    };
    if (match.landscape.indestructible || !std::ranges::any_of(BORES_AHEAD, [&](std::int32_t ahead) {
            return bore_meets_land(match, at(ahead).x.whole(), at(ahead).y.whole());
        })) {
        return;
    }

    for (const std::int32_t ahead : BORES_AHEAD) {
        const VehiclePoint middle = at(ahead);
        cut_crater(match, BORE_RADIUS, middle.x.whole(), middle.y.whole());
        delivery.emit(LandBored{.radius = BORE_RADIUS, .x = middle.x.whole(), .y = middle.y.whole()});
    }

    vehicle.block.boring = HELD_BY_LAND;
}

// In the land it goes where its drill points, up or down as on the level.
void follow_drill(Vehicle& vehicle, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    EntityBlock& entity = vehicle.entity.block;
    VehicleBlock& block = vehicle.block;
    const VehicleAim way = bore_way(block);
    const Fixed speed = Fixed::from_raw(traits_of(block.kind).top_speed / HUNDRED * DRILL_SPEED_PERCENT);
    const Fixed dx = way.dx * speed;
    const Fixed dy = way.dy * speed;
    --block.boring;
    block.drive = block.facing * speed.raw();
    if (move_to(match, delivery.self(), entity.x + dx, entity.y + dy)) {
        block.rolled = math::wrapping_add(block.rolled, speed.raw());
    }

    // It leaves the land with the speed it has.
    entity.speed_x = block.boring == 0 ? dx : Fixed{};
    entity.speed_y = block.boring == 0 ? dy : Fixed{};
}

// Drilling, the Drillboat is as round as its tunnel, and until it is clear of
// the tunnel again.
void fit_tunnel(Vehicle& vehicle, const MatchState& match) {
    constexpr auto BOAT_SHAPE =
        static_cast<std::uint32_t>(FIRST_VEHICLE_SHAPE + std::to_underlying(VehicleKind::DRILL_BOAT));
    EntityBlock& entity = vehicle.entity.block;
    if (vehicle.block.action == VehicleAction::DRILL) {
        entity.shape = static_cast<std::uint32_t>(BORING_SHAPE);
    } else if (in_tunnel(vehicle) && probe_shape(match, BOAT_SHAPE, entity.x, entity.y, LAND_BIT) == NO_OBJECT) {
        entity.shape = BOAT_SHAPE;
    }
}

// Up and Down turn its heading while it drills.
void steer_drill(Vehicle& vehicle, const MatchState& match) {
    VehicleBlock& block = vehicle.block;
    fit_tunnel(vehicle, match);
    block.heading = block.action == VehicleAction::DRILL
                        ? std::clamp(block.heading - block.lift * HEADING_STEP, STEEPEST_UP, STEEPEST_DOWN)
                        : 0;
}

// The gravity it feels now; what held it up lets it go again.
void feel_gravity(Vehicle& vehicle) {
    const VehicleBlock& block = vehicle.block;
    EntityBlock& entity = vehicle.entity.block;
    const bool held = block.boring != 0 || block.action == VehicleAction::FLIP;
    const Fixed gravity = Fixed::from_raw(held ? 0 : traits_of(block.kind).gravity);
    if (entity.gravity_scale != gravity) {
        entity.gravity_scale = gravity;
        entity.resting = 0;
    }
}

// Off the ground.
void sail(Vehicle& vehicle, bool bound) {
    EntityBlock& entity = vehicle.entity.block;
    VehicleBlock& block = vehicle.block;
    const VehicleTraits& traits = traits_of(block.kind);
    block.falling = entity.speed_y.raw();
    block.crouch = 0;
    block.drive = 0;
    if (block.kind == VehicleKind::HELICOPTER) {
        return;
    }

    if (block.kind == VehicleKind::MECH) {
        block.lifting = block.lift > 0 && entity.speed_y.raw() > 0 && !bound ? 1 : 0;
        if (block.lifting != 0) {
            entity.speed_y = std::min(entity.speed_y, Fixed::from_raw(GLIDE_SPEED));
        }
    }

    if (block.steer != 0 && block.steer * entity.speed_x.raw() < traits.top_speed) {
        entity.speed_x += Fixed::from_raw(block.steer * traits.air_steering);
    }
}

// It leaves the ground once it has crouched, keeping the speed it still has.
void leap(Vehicle& vehicle, MatchDelivery& delivery) {
    EntityBlock& entity = vehicle.entity.block;
    VehicleBlock& block = vehicle.block;
    const VehicleTraits& traits = traits_of(block.kind);
    const bool high = block.leaps_high != 0;
    entity.speed_x = Fixed::from_raw(block.drive + (high ? 0 : block.facing * traits.leap_ahead));
    entity.speed_y = Fixed::from_raw(-(high ? traits.high_leap_speed : traits.leap_speed));
    entity.resting = 0;
    block.drive = 0;
    block.drive_left = 0;
    block.afloat = 0;
    block.jumps = 1;
    kick_up_dust(vehicle, delivery);
}

// How fast its keys, or its drill, have it go along the ground or the water.
void drive(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    const VehicleTraits& traits = traits_of(block.kind);
    const bool afloat = block.afloat != 0;
    const std::int32_t top = afloat ? WATER_SPEED : traits.top_speed;
    std::int32_t target = block.steer * top;
    if (block.kind == VehicleKind::HELICOPTER) {
        target = 0;
    } else if (block.action == VehicleAction::DRILL) {
        target = block.facing * (top / HUNDRED * DRILL_SPEED_PERCENT);
    }

    // The sea goes on past the map; the Drillboat doesn't.
    const std::int32_t x = vehicle.entity.block.x.whole();
    if (afloat && ((x < 0 && target < 0) || (x > delivery.context().setup.map_width && target > 0))) {
        target = 0;
        block.drive = 0;
    }

    const bool speeds_up = target != 0 && (block.drive == 0 || (block.drive > 0) == (target > 0)) &&
                           wrapping_abs(block.drive) < wrapping_abs(target);
    const std::int32_t step =
        speeds_up ? (afloat ? WATER_ACCELERATION : traits.acceleration) : (afloat ? WATER_BRAKING : traits.braking);
    block.drive = toward(block.drive, target, step);
    roll_along(vehicle, delivery);
}

// Its worm's keys as they may move it now.
bool take_keys(Vehicle& vehicle, bool keys) {
    VehicleBlock& block = vehicle.block;
    if (!keys) {
        block.steer = 0;
        block.lift = 0;
        block.crouch = 0;
    }

    const bool bound = block.action == VehicleAction::SLAM || block.action == VehicleAction::POUND ||
                       block.action == VehicleAction::FLIP;
    if (bound) {
        block.steer = 0;
    } else if (block.steer != 0 && block.steer != block.facing) {
        block.facing = block.steer;
        if (block.boring != 0) {
            block.lean = -block.lean;
        }
    }

    return bound;
}

// Its keys, and what the ground and the air do to it.
void move(Vehicle& vehicle, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    EntityBlock& entity = vehicle.entity.block;
    VehicleBlock& block = vehicle.block;
    const bool keys = driven(match, block);
    const bool bound = take_keys(vehicle, keys);
    aim_gun(block);
    if (block.kind == VehicleKind::DRILL_BOAT) {
        steer_drill(vehicle, match);
    }

    feel_gravity(vehicle);
    if (block.boring != 0) {
        lean(vehicle, true, match);
        follow_drill(vehicle, delivery);
        return;
    }

    if (block.kind == VehicleKind::DRILL_BOAT) {
        float_boat(vehicle, delivery);
    }

    const bool grounded = on_ground(vehicle, delivery);
    if (block.kind == VehicleKind::HELICOPTER) {
        fly_helicopter(vehicle, keys, grounded, delivery);
    } else {
        lean(vehicle, grounded, match);
    }

    if ((!grounded || entity.speed_y.raw() < 0) && block.afloat == 0) {
        sail(vehicle, bound);
        return;
    }

    if (std::exchange(block.falling, 0) >= HARD_LANDING) {
        kick_up_dust(vehicle, delivery);
    }

    if (block.kind != VehicleKind::HELICOPTER) {
        block.lifting = 0;
    }

    block.jumps = 0;
    block.parachute = 0;
    // What speed it came down with or was knocked to, it rolls on with.
    if (entity.speed_x.raw() != 0) {
        block.drive = std::clamp(entity.speed_x.raw(), -FASTEST_KNOCKED, FASTEST_KNOCKED);
        entity.speed_x = {};
    }

    if (block.crouch > 0) {
        block.steer = 0;
        if (--block.crouch == 0) {
            leap(vehicle, delivery);
            return;
        }
    }

    drive(vehicle, delivery);
}

// How far along its aim a shot starts: at the muzzle, or past it where a shell
// there would still touch the vehicle.
std::int32_t clear_of_itself(const Vehicle& vehicle, const VehiclePoint& pivot, const VehicleAim& aim) {
    constexpr std::int32_t SHELL = 8;
    constexpr std::int32_t FARTHEST = 90;
    const VehicleTraits& traits = traits_of(vehicle.block.kind);
    const EntityBlock& entity = vehicle.entity.block;
    std::int32_t out = traits.muzzle;
    while (out < FARTHEST &&
           wrapping_abs((pivot.x + scaled(aim.dx, out) - entity.x).whole()) < traits.width / 2 + SHELL &&
           wrapping_abs((pivot.y + scaled(aim.dy, out) - entity.y).whole()) < traits.height / 2 + SHELL) {
        ++out;
    }

    return out;
}

// A shot of its gun as its worm lets it go: from the muzzle, at `speed` pixels
// a frame along the aim (1 for a bullet, whose speed is its way), straying up
// to `strays` degrees either way.
LaunchParams aimed_shot(const Vehicle& vehicle, std::int32_t speed, std::int32_t strays, MatchState& match) {
    const VehicleBlock& block = vehicle.block;
    const VehiclePoint pivot = vehicle_gun(vehicle);
    VehicleBlock turned = block;
    if (strays != 0) {
        const std::int32_t draw = static_cast<std::int32_t>(draw_match_random(match) & 0xFFFFU) - 0x8000;
        // Half a turn is 0x10000 of the aim's units, so twice a turn's share.
        turned.aim = math::wrapping_add(turned.aim, math::wrapping_mul(draw, strays) / 90);
    }

    const VehicleAim aim = vehicle_aim(turned);
    const std::int32_t muzzle = clear_of_itself(vehicle, pivot, aim);
    LaunchParams launch;
    launch.team = block.team;
    launch.worm = block.worm;
    launch.x = pivot.x + scaled(aim.dx, muzzle);
    launch.y = pivot.y + scaled(aim.dy, muzzle);
    launch.speed_x = scaled(aim.dx, speed);
    launch.speed_y = scaled(aim.dy, speed);
    return launch;
}

// `launch` leaves as its worm's shot, which spares the vehicle and the worm.
template <std::invocable<MatchDelivery&> Launch>
void let_go(Vehicle& vehicle, ids::BtSound sound, MatchDelivery& delivery, Launch launch) {
    queue_bt_sound(delivery, vehicle.entity.block, sound);
    vehicle.block.flash = FLASH_FRAMES;
    vehicle.block.own_blast = 1;
    with_rider(vehicle, delivery, [&launch](Worm& worm, MatchDelivery& own) {
        const std::uint32_t targetable = std::exchange(worm.entity.block.targetable, 0U);
        worm.block.burst_shots = 1;
        worm.block.burst_length = 1;
        launch(own);
        worm.entity.block.targetable = targetable;
    });
    vehicle.block.own_blast = 0;
}

const WeaponDef& weapon_def_of(const MatchState& match, VehicleKind kind) {
    return weapon_def(match.setup, weapon_of(kind));
}

void fire_bullet(Vehicle& vehicle, std::int32_t strays, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    WeaponDef weapon = weapon_def_of(match, vehicle.block.kind);
    if (vehicle.block.kind == VehicleKind::SNIPER_RIFLE) {
        const std::uint32_t draw = (draw_match_random(match) >> 8) & 0xFFFFU;
        const std::int32_t damage = LEAST_SNIPED + static_cast<std::int32_t>(draw % (MOST_SNIPED - LEAST_SNIPED + 1));
        change_weapon_settings<GunSettings>(weapon, [damage](GunSettings& gun) { gun.damage = damage; });
    }

    const LaunchParams launch = aimed_shot(vehicle, 1, strays, match);
    const ids::BtSound sound = vehicle.block.kind == VehicleKind::SNIPER_RIFLE  ? ids::BtSound::SNIPER_SHOT
                               : vehicle.block.kind == VehicleKind::DUBSTEP_GUN ? ids::BtSound::DUBSTEP_BEAT
                                                                                : ids::BtSound::MOUNTED_SHOT;
    let_go(vehicle, sound, delivery, [&](MatchDelivery& own) { fire_gun(own, weapon, launch); });
    if (vehicle.block.kind != VehicleKind::DUBSTEP_GUN) {
        eject_case(vehicle, delivery);
    }
}

void fire_shell(Vehicle& vehicle, std::int32_t speed, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const LaunchParams launch = aimed_shot(vehicle, speed, 0, match);
    const ids::BtSound sound =
        vehicle.block.kind == VehicleKind::TANK ? ids::BtSound::TANK_SHOT : ids::BtSound::MORTAR_SHOT;
    let_go(vehicle, sound, delivery,
           [&](MatchDelivery& own) { launch_projectile(own, weapon_def_of(match, vehicle.block.kind), launch); });
}

void fire_flame(Vehicle& vehicle, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const LaunchParams launch = aimed_shot(vehicle, FLAME_SPEED, FLAME_BURST.strays, match);
    let_go(vehicle, ids::BtSound::GAS_HISS, delivery,
           [&](MatchDelivery& own) { throw_flame(own, weapon_def_of(match, vehicle.block.kind), launch); });
}

// The entities the vehicle strikes for which `struck` holds, found before any
// is, as a strike changes the lists.
template <std::predicate<const EntityBlock&> Struck>
std::vector<ObjectId> struck_things(const MatchState& match, ObjectId self, const Struck& struck) {
    std::vector<ObjectId> found;
    for (std::size_t index = 0; index < match.world.entities.size(); ++index) {
        const ObjectId id = match.world.entities[index];
        const EntityBase* const entity = id == NO_OBJECT || id == self ? nullptr : entity_of(match, id);
        if (entity != nullptr && (layer_bit(entity->block.layer) & STRUCK_LAYERS) != 0 && struck(entity->block)) {
            found.push_back(id);
        }
    }

    return found;
}

// A push for each but its own worm, which stands at a gun.
void push_things(const Vehicle& vehicle, const std::vector<ObjectId>& things, const Push& push,
                 MatchDelivery& delivery) {
    const ObjectId own = rider_id(delivery.context(), vehicle.block);
    for (const ObjectId id : things) {
        if (id != own && delivery.context().objects.find(id) != nullptr) {
            send_to(delivery, id, push);
        }
    }
}

// A beat goes along the barrel until land or its reach stops it.
void drop_a_beat(Vehicle& vehicle, MatchDelivery& delivery) {
    constexpr std::int32_t STEP = 4;
    fire_bullet(vehicle, BEAT_STRAYS, delivery);
    const MatchState& match = delivery.context();
    const VehiclePoint pivot = vehicle_gun(vehicle);
    const VehicleAim aim = vehicle_aim(vehicle.block);
    std::int32_t along = traits_of(vehicle.block.kind).muzzle;
    while (along < FARTHEST_BEAT && !landscape_solid(match, (pivot.x + scaled(aim.dx, along)).whole(),
                                                     (pivot.y + scaled(aim.dy, along)).whole())) {
        along += STEP;
    }

    vehicle.block.beam = along;
    vehicle.block.flash = BEAT_FLASH;
}

// What is within so many pixels of `at` across and up takes the vehicle's blow;
// whether anything did. A worm the attack has hurt already is spared if `once`.
struct Blow {
    VehiclePoint at;
    std::int32_t across = 0;
    std::int32_t up = 0;
    bool once = false;
};

bool run_into(const Vehicle& vehicle, const Blow& blow, const Push& push, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    std::vector<ObjectId> things = struck_things(match, delivery.self(), [&](const EntityBlock& entity) {
        return wrapping_abs((entity.x - blow.at.x).whole()) < blow.across &&
               wrapping_abs((entity.y - blow.at.y).whole()) < blow.up;
    });
    if (blow.once) {
        std::erase_if(things, [&match](ObjectId id) {
            const auto* const worm = std::get_if<Worm>(&match.objects.at(id).kind);
            return worm != nullptr && match.bt.mounted_hurt.at(worm->block.team - 1).at(worm->block.slot - 1) != 0;
        });
    }

    push_things(vehicle, things, push, delivery);
    return !things.empty();
}

void slam(Vehicle& vehicle, std::int32_t ahead, MatchDelivery& delivery) {
    const EntityBlock& entity = vehicle.entity.block;
    const std::int32_t feet = traits_of(vehicle.block.kind).height / 2;
    vehicle.block.own_blast = 1;
    explode(delivery, entity.x + Fixed::from_int(vehicle.block.facing * ahead), entity.y + Fixed::from_int(feet),
            FULL_PUSH, SLAM_BLAST, 1, vehicle.block.team);
    vehicle.block.own_blast = 0;
}

void tick_drill(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    if (block.action_frames % BORE_EVERY == 0) {
        bore(vehicle, delivery);
    }

    if (block.gun_wait == 0) {
        const VehiclePoint pivot = vehicle_gun(vehicle);
        const VehicleAim aim = vehicle_aim(block);
        const VehiclePoint tip{.x = pivot.x + scaled(aim.dx, traits_of(block.kind).muzzle / 2),
                               .y = pivot.y + scaled(aim.dy, traits_of(block.kind).muzzle / 2)};
        if (run_into(vehicle, {.at = tip, .across = DRILL_HITS, .up = DRILL_HITS},
                     Push{.kind = PushKind::GUNFIRE,
                          .x = tip.x,
                          .y = tip.y,
                          .dx = block.facing * DRILL_PUSH,
                          .dy = -DRILL_LIFT,
                          .damage = DRILL_DAMAGE,
                          .team = block.team},
                     delivery)) {
            block.gun_wait = DRILL_AGAIN;
        }
    }

    if (block.action_frames >= DRILL_FRAMES) {
        finish_action(vehicle, delivery);
    }
}

void tick_flip(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    EntityBlock& entity = vehicle.entity.block;
    const bool rises = block.action_frames <= BOOST_FRAMES;
    entity.speed_x = {};
    entity.speed_y = Fixed::from_raw(rises ? -BOOST_SPEED : 0);
    entity.resting = 0;
    if (rises) {
        static_cast<void>(run_into(
            vehicle,
            {.at = {.x = entity.x, .y = entity.y}, .across = FLIP_HITS_ACROSS, .up = FLIP_HITS_UP, .once = true},
            Push{.kind = PushKind::GUNFIRE,
                 .x = entity.x,
                 .y = entity.y,
                 .dx = block.facing * FLIP_PUSH,
                 .dy = -FLIP_LIFT,
                 .damage = FLIP_DAMAGE,
                 .team = block.team},
            delivery));
    }

    if (block.action_frames >= FLIP_FRAMES) {
        finish_action(vehicle, delivery);
    }
}

// The step of the tune this frame begins, if it does: whether it has a beat, or
// nothing once the tune is over.
std::optional<bool> beat_now(std::int32_t frames) {
    constexpr auto BAR = static_cast<std::int32_t>(TUNE.front().size());
    if (frames < TUNE_STARTS || (frames - TUNE_STARTS) % STEP_FRAMES != 0) {
        return false;
    }

    const std::int32_t step = (frames - TUNE_STARTS) / STEP_FRAMES;
    if (step >= BAR * std::ssize(TUNE)) {
        return std::nullopt;
    }

    return TUNE.at(static_cast<std::size_t>(step / BAR)).at(static_cast<std::size_t>(step % BAR)) == 'x';
}

void play_tune(Vehicle& vehicle, MatchDelivery& delivery) {
    const std::optional<bool> beat = beat_now(vehicle.block.action_frames);
    if (!beat) {
        finish_action(vehicle, delivery);
    } else if (*beat) {
        drop_a_beat(vehicle, delivery);
    }
}

void tick_burst(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    if (block.kind == VehicleKind::DUBSTEP_GUN) {
        play_tune(vehicle, delivery);
        return;
    }

    if (block.gun_wait > 0) {
        return;
    }

    if (block.shots_left <= 0) {
        finish_action(vehicle, delivery);
        return;
    }

    --block.shots_left;
    switch (block.kind) {
    case VehicleKind::TANK:
        fire_shell(vehicle, SHELL_SPEED, delivery);
        block.gun_wait = block.shots_left == 0 ? 0 : block.shots_left % 2 != 0 ? SHELL_WAIT : PAIR_WAIT;
        return;
    case VehicleKind::MORTAR:
        fire_shell(vehicle, BOMB_SPEED, delivery);
        block.gun_wait = block.shots_left == 0 ? 0 : BOMB_WAIT;
        return;
    case VehicleKind::HELICOPTER:
        fire_bullet(vehicle, HELICOPTER_BURST.strays, delivery);
        block.gun_wait = HELICOPTER_BURST.wait;
        return;
    case VehicleKind::MACHINE_GUN:
        fire_bullet(vehicle, MACHINE_GUN_BURST.strays, delivery);
        block.gun_wait = MACHINE_GUN_BURST.wait;
        return;
    default:
        fire_flame(vehicle, delivery);
        block.gun_wait = FLAME_BURST.wait;
        return;
    }
}

void tick_pound(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    // It counts from its landing once it is down.
    if (block.shots_left > 0) {
        if (on_ground(vehicle, delivery)) {
            block.shots_left = 0;
            block.action_frames = 0;
            slam(vehicle, 0, delivery);
        } else if (block.action_frames >= LONGEST_POUND) {
            finish_action(vehicle, delivery);
        }

        return;
    }

    if (block.action_frames >= POUND_RISES) {
        finish_action(vehicle, delivery);
    }
}

void tick_action(Vehicle& vehicle, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    VehicleBlock& block = vehicle.block;
    block.gun_wait = std::max(block.gun_wait - 1, 0);
    block.flash = std::max(block.flash - 1, 0);
    if (block.action == VehicleAction::NONE) {
        return;
    }

    hold_physics(match, HELD_FRAMES);
    ++block.action_frames;
    if (!driven(match, block)) {
        finish_action(vehicle, delivery);
        return;
    }

    switch (block.action) {
    case VehicleAction::BURST:
        tick_burst(vehicle, delivery);
        return;
    case VehicleAction::SLAM:
        if (block.action_frames == SLAM_LANDS) {
            slam(vehicle, traits_of(block.kind).muzzle, delivery);
        } else if (block.action_frames >= SLAM_FRAMES) {
            finish_action(vehicle, delivery);
        }

        return;
    case VehicleAction::POUND:
        tick_pound(vehicle, delivery);
        return;
    case VehicleAction::DRILL:
        tick_drill(vehicle, delivery);
        return;
    default:
        tick_flip(vehicle, delivery);
        return;
    }
}

void begin(VehicleBlock& block, VehicleAction action, std::int32_t shots) {
    block.action = action;
    block.action_frames = 0;
    block.shots_left = shots;
    block.gun_wait = 0;
}

// In the water it goes down, and its worm swims for it.
void sink(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    const EntityBlock& entity = vehicle.entity.block;
    if (entity.drowned == 0) {
        return;
    }

    throw_rider_out(vehicle, delivery);
    block.parachute = 0;
    block.bubble_phase += 0x4000;
    while (block.bubble_phase >= static_cast<std::uint32_t>(PIXEL)) {
        block.bubble_phase -= static_cast<std::uint32_t>(PIXEL);
        release_bubble(delivery, {.x = entity.x, .y = entity.y, .sizing = BubbleSizing::HIGH_QUARTER});
    }
}

void keep_in_view(const Vehicle& vehicle, MatchState& match) {
    const EntityBlock& entity = vehicle.entity.block;
    // Afloat it has its weight still, and goes nowhere by it.
    const bool lies_afloat = vehicle.block.afloat != 0 && entity.speed_x.raw() == 0 && entity.speed_y.raw() == 0;
    if ((lies_afloat || !physically_active(entity)) && vehicle.block.drive == 0 && vehicle.block.wrecked == 0 &&
        vehicle.block.action == VehicleAction::NONE) {
        return;
    }

    touch_handle(match, vehicle.block.handle_slot);
    record_focus(match, entity.x, entity.y,
                 occupied(vehicle.block) ? FocusReason::MOVING_WORM : FocusReason::MOVING_OBJECT);
    hold_physics(match, HELD_FRAMES);
}

void frame(Vehicle& vehicle, const Message& message, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    receive_as_entity(vehicle.entity, message, delivery);
    VehicleBlock& block = vehicle.block;
    EntityBlock& entity = vehicle.entity.block;
    look_after_rider(vehicle, delivery);
    if (entity.y.whole() >= match.data.frame.lowest_spawn_y) {
        throw_rider_out(vehicle, delivery);
        take_apart(vehicle, delivery);
        return;
    }

    sink(vehicle, delivery);
    // A wreck goes up in the end, but for one under water.
    if (block.wrecked > 1) {
        --block.wrecked;
    } else if (block.wrecked == 1 && entity.drowned == 0) {
        block.wrecked = 0;
        blow_up(vehicle, delivery);
        return;
    }

    if (block.parachute != 0) {
        entity.speed_y = std::min(entity.speed_y, Fixed::from_raw(CHUTE_SPEED));
    }

    if (entity.drowned == 0) {
        move(vehicle, delivery);
    }

    run_engine(vehicle, delivery);
    if (entity.drowned == 0) {
        puff(vehicle, block.humming != 0, block.falling == 0, delivery);
    }

    tick_action(vehicle, delivery);
    seat_rider(vehicle, match);
    keep_in_view(vehicle, match);
    block.steer = 0;
    block.lift = 0;
}

bool starts(Vehicle& vehicle, std::int32_t limit, bool runs, MatchDelivery& delivery) {
    bool started = false;
    const VehicleKind kind = vehicle.block.kind;
    with_rider(vehicle, delivery,
               [&](Worm& worm, MatchDelivery& own) { started = start_mounted_shot(worm, kind, limit, runs, own); });
    return started;
}

void start_pound(Vehicle& vehicle) {
    EntityBlock& entity = vehicle.entity.block;
    entity.speed_x = {};
    entity.speed_y = Fixed::from_raw(POUND_SPEED);
    entity.resting = 0;
}

}  // namespace

VehicleAim vehicle_aim(const VehicleBlock& block) {
    const std::int32_t angle = block.facing < 0 ? math::wrapping_sub(0x20000, block.aim) : block.aim;
    const bool turns_with_it =
        block.kind == VehicleKind::TANK || block.kind == VehicleKind::MORTAR || block.kind == VehicleKind::DRILL_BOAT;
    const math::Angle turn{static_cast<std::uint16_t>(angle / 2 - (turns_with_it ? block.lean : 0))};
    return {.dx = math::sine(turn), .dy = math::cosine(turn)};
}

VehiclePoint vehicle_point(const VehicleBlock& block, const VehiclePoint& middle, std::int32_t across,
                           std::int32_t down) {
    const std::int32_t foot = traits_of(block.kind).height / 2;
    const std::int32_t right = block.facing * across;
    // It leans about the ground under its middle, or a point above that.
    const std::int32_t about = foot + block.sag - block.raised;
    const std::int32_t up = foot - block.raised - down;
    const math::Angle lean{static_cast<std::uint16_t>(block.lean)};
    const Fixed sine = math::sine(lean);
    const Fixed cosine = math::cosine(lean);
    return {.x = middle.x + scaled(cosine, right) + scaled(sine, up),
            .y = middle.y + Fixed::from_int(about) + scaled(sine, right) - scaled(cosine, up)};
}

VehiclePoint vehicle_seat(const Vehicle& vehicle) {
    const VehicleTraits& traits = traits_of(vehicle.block.kind);
    return vehicle_point(vehicle.block, {.x = vehicle.entity.block.x, .y = vehicle.entity.block.y}, traits.seat_x,
                         traits.seat_y);
}

VehiclePoint vehicle_gun(const Vehicle& vehicle) {
    const VehicleTraits& traits = traits_of(vehicle.block.kind);
    return vehicle_point(vehicle.block, {.x = vehicle.entity.block.x, .y = vehicle.entity.block.y}, traits.gun_x,
                         traits.gun_y);
}

const Worm* worm_in(const MatchState& match, const VehicleBlock& block) {
    const ObjectId id = rider_id(match, block);
    return id == NO_OBJECT ? nullptr : &match.objects.get<Worm>(id);
}

std::int32_t dance_hop(const MatchState& match) {
    // A hop to every fourth step of the tune.
    constexpr std::int32_t HOP = 4 * STEP_FRAMES;
    constexpr std::int32_t HIGHEST = 5;
    if (!match.setup.bt.vehicles.any()) {
        return 0;
    }

    const SlotList& list = match.world.layers[static_cast<std::size_t>(Layer::VEHICLES)];
    for (std::size_t index = 0; index < list.size(); ++index) {
        const auto* const node = match.objects.find(list[index]);
        const auto* const vehicle = node == nullptr ? nullptr : std::get_if<Vehicle>(&node->kind);
        if (vehicle != nullptr && vehicle->block.kind == VehicleKind::DUBSTEP_GUN &&
            vehicle->block.action == VehicleAction::BURST && vehicle->block.action_frames >= TUNE_STARTS) {
            const std::int32_t at = (vehicle->block.action_frames - TUNE_STARTS) % HOP;
            return at * (HOP - at) * HIGHEST * 4 / (HOP * HOP);
        }
    }

    return 0;
}

std::int32_t vehicle_half_width(const MatchState& match, ObjectId id) {
    const auto* const node = match.objects.find(id);
    const auto* const vehicle = node == nullptr ? nullptr : std::get_if<Vehicle>(&node->kind);
    return vehicle == nullptr ? 0 : traits_of(vehicle->block.kind).width / 2;
}

void swallow_vehicle(Vehicle& vehicle, MatchDelivery& delivery) {
    throw_rider_out(vehicle, delivery);
    take_apart(vehicle, delivery);
}

void fire_vehicle(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    // Once it plays, the Dubstep Gun's tune goes on to its end.
    if ((block.action == VehicleAction::BURST && block.kind != VehicleKind::DUBSTEP_GUN) ||
        block.action == VehicleAction::DRILL) {
        finish_action(vehicle, delivery);
        return;
    }

    if (block.action != VehicleAction::NONE || block.wrecked != 0) {
        return;
    }

    if (block.kind == VehicleKind::SNIPER_RIFLE) {
        if (starts(vehicle, 1, false, delivery)) {
            fire_bullet(vehicle, 0, delivery);
            finish_action(vehicle, delivery);
        }

        return;
    }

    if (!starts(vehicle, 1, true, delivery)) {
        return;
    }

    switch (block.kind) {
    case VehicleKind::TANK:
        begin(block, VehicleAction::BURST, TANK_SHELLS);
        return;
    case VehicleKind::MORTAR:
        begin(block, VehicleAction::BURST, MORTAR_BOMBS);
        return;
    case VehicleKind::HELICOPTER:
        begin(block, VehicleAction::BURST, HELICOPTER_BURST.shots);
        return;
    case VehicleKind::MACHINE_GUN:
        begin(block, VehicleAction::BURST, MACHINE_GUN_BURST.shots);
        return;
    case VehicleKind::FLAMETHROWER:
        begin(block, VehicleAction::BURST, FLAME_BURST.shots);
        return;
    case VehicleKind::DUBSTEP_GUN:
        begin(block, VehicleAction::BURST, 0);
        return;
    case VehicleKind::MECH:
        queue_bt_sound(delivery, vehicle.entity.block, ids::BtSound::MECH_SWING);
        if (on_ground(vehicle, delivery)) {
            begin(block, VehicleAction::SLAM, 0);
        } else {
            begin(block, VehicleAction::POUND, 1);
            start_pound(vehicle);
        }

        return;
    case VehicleKind::DRILL_BOAT:
        begin(block, VehicleAction::DRILL, 0);
        hold_loop(vehicle, ids::BtSound::BOAT_DRILL, PIXEL, ProjectileSound::DIGGING, delivery);
        return;
    default:
        begin(block, VehicleAction::FLIP, 0);
        block.crouch = 0;
        queue_bt_sound(delivery, vehicle.entity.block, ids::BtSound::CAR_BOOST);
        return;
    }
}

void jump_vehicle(Vehicle& vehicle, MatchDelivery& delivery) {
    VehicleBlock& block = vehicle.block;
    const VehicleTraits& traits = traits_of(block.kind);
    const bool held = block.action == VehicleAction::SLAM || block.action == VehicleAction::POUND ||
                      block.action == VehicleAction::FLIP;
    if (block.wrecked != 0 || held || block.boring != 0 || traits.leap_speed == 0) {
        return;
    }

    if (block.crouch > 0) {
        block.leaps_high = 1;
        return;
    }

    if (block.jumps == 0 && (block.afloat != 0 || on_ground(vehicle, delivery))) {
        block.crouch = traits.crouch;
        block.leaps_high = 0;
        return;
    }

    if (block.jumps < 2 && traits.second_leap_speed != 0) {
        EntityBlock& entity = vehicle.entity.block;
        entity.speed_y = Fixed::from_raw(-traits.second_leap_speed);
        entity.resting = 0;
        block.jumps = 2;
    }
}

ObjectId construct_vehicle(MatchState& match, ObjectId owner, VehicleKind kind, Fixed x, Fixed y, bool parachute) {
    const auto shape = static_cast<std::uint32_t>(FIRST_VEHICLE_SHAPE) + static_cast<std::uint32_t>(kind);
    const VehicleTraits& traits = traits_of(kind);
    Vehicle vehicle{};
    vehicle.entity.block = new_entity_block(match, Layer::VEHICLES, shape);
    vehicle.block.kind = kind;
    vehicle.block.health = traits.health;
    if (kind == VehicleKind::HELICOPTER) {
        // Its gun points straight down and it banks about its middle.
        vehicle.block.aim = 0;
        vehicle.block.raised = traits.height / 2;
    }

    const ObjectId id = match.objects.add(owner, std::move(vehicle));
    join_world(match, id, Layer::VEHICLES);
    Vehicle& placed = match.objects.get<Vehicle>(id);
    placed.block.handle_slot = take_handle(match);
    touch_handle(match, placed.block.handle_slot);
    placed.block.parachute = parachute ? 1 : 0;
    EntityBlock& entity = placed.entity.block;
    entity.x = x;
    entity.y = y;
    entity.collides_with = LAND_BIT | (kind == VehicleKind::DRILL_BOAT ? 0U : WATER_BIT);
    entity.bounce_x = Fixed::from_raw(kind == VehicleKind::HELICOPTER ? BOUNCE_ACROSS : LEAST_BOUNCE);
    entity.bounce_y = Fixed::from_raw(kind == VehicleKind::HELICOPTER ? BOUNCE_UP : 0);
    entity.gravity_scale = Fixed::from_raw(traits.gravity);
    entity.wind_scale = {};
    entity.mass = Fixed::from_raw(traits.mass);
    entity.targetable = 1;

    if (!parachute) {
        for (Fixed at = y; at.whole() < match.data.frame.water_level; at += Fixed::from_int(1)) {
            if (probe_shape(match, shape, x, at, LAND_BIT) != NO_OBJECT) {
                break;
            }

            entity.y = at;
            entity.resting = std::min(entity.resting, 0);
        }
    }

    return id;
}

void receive(Vehicle& vehicle, const Message& message, MatchDelivery& delivery) {
    switch (message.id) {
    case MessageId::FRAME:
        frame(vehicle, message, delivery);
        return;
    case MessageId::RENDER:
        return;
    case MessageId::EXPLOSION:
        hit_by_explosion(vehicle, message, delivery);
        return;
    case MessageId::PUSH:
        hit_by_push(vehicle, message, delivery);
        return;
    default:
        receive_as_entity(vehicle.entity, message, delivery);
        return;
    }
}

}  // namespace wh::sim
