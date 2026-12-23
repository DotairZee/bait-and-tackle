// SPDX-License-Identifier: GPL-3.0-or-later
#include <worms/worm_riding.hh>

#include <match/registry.hh>
#include <match/send.hh>
#include <objects/vehicle.hh>
#include <teams/team_records.hh>
#include <weapons/projectile_sound.hh>
#include <world/collision.hh>
#include <world/entities.hh>
#include <worms/worm.hh>
#include <worms/worm_teleport.hh>
#include <worms/worm_weapons.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/weapon_put_away.hh>
#include <wh/sim/messages/weapon_used.hh>
#include <wh/sim/state/manager.hh>

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

namespace wh::sim {

namespace {

using math::Fixed;
using math::wrapping_abs;

constexpr Fixed THROWN_UP = Fixed::from_raw(-0x48000);
constexpr Fixed THROWN_BACK = Fixed::from_raw(0x18000);

const Vehicle* vehicle_at(const MatchState& match, ObjectId id) {
    const auto* const node = match.objects.find(id);
    return node == nullptr ? nullptr : std::get_if<Vehicle>(&node->kind);
}

template <std::invocable<Vehicle&, MatchDelivery&> Act>
void with_vehicle(const Worm& worm, MatchDelivery& delivery, Act act) {
    const ObjectId id = vehicle_of(delivery.context(), worm);
    if (id == NO_OBJECT) {
        return;
    }

    delivery.call(id, [&act](auto& object, MatchDelivery& own) {
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Vehicle>) {
            act(object, own);
        }
    });
}

// A worm at a gun can be hit there like any other.
void stand_in_the_open(Worm& worm, MatchDelivery& delivery) {
    EntityBlock& entity = worm.entity.block;
    entity.targetable = 1;
    entity.collides_with = worm.block.saved_collides_with;
    change_layer(delivery.context(), delivery.self(), Layer::STANDING_WORMS);
}

// Whoever has the vehicle is thrown out of it.
void take_over(ObjectId id, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    const VehicleBlock& block = match.objects.get<Vehicle>(id).block;
    if (!occupied(block)) {
        return;
    }

    const ObjectId holder = find_registered(match.objects, block.worm + 16 * block.team, RegistryKind::WORM);
    if (holder != NO_OBJECT) {
        delivery.call(holder, [](auto& object, MatchDelivery& own) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
                throw_out(object, own);
            }
        });
    }
}

void climb_in(Worm& worm, ObjectId id, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    take_over(id, delivery);
    Vehicle& vehicle = match.objects.get<Vehicle>(id);
    set_state(worm, WormState::RIDING, delivery);
    vehicle.block.team = static_cast<std::int32_t>(worm.block.team);
    vehicle.block.worm = static_cast<std::int32_t>(worm.block.slot);
    vehicle.block.steer = 0;
    vehicle.block.lift = 0;
    // The last worm's wait is not this one's.
    vehicle.block.gun_wait = 0;
    worm.block.facing = vehicle.block.facing;
    const VehiclePoint seat = vehicle_seat(vehicle);
    worm.entity.block.x = seat.x;
    worm.entity.block.y = seat.y;
    if (mounted_gun(vehicle.block.kind)) {
        stand_in_the_open(worm, delivery);
    } else {
        queue_bt_sound(delivery, worm.entity.block, ids::BtSound::VEHICLE_HATCH);
    }
}

// Its vehicle has it no more. A shot begun is over first.
void leave(Worm& worm, MatchDelivery& delivery) {
    stop_mounted_shot(worm, delivery);
    with_vehicle(worm, delivery, [](Vehicle& vehicle, MatchDelivery&) {
        vehicle.block.team = 0;
        vehicle.block.worm = 0;
        vehicle.block.lifting = 0;
    });
}

void step_clear(Worm& worm, MatchDelivery& delivery) {
    EntityBlock& entity = worm.entity.block;
    if (const auto clear = find_clearance(delivery.context(), delivery.self(), entity.x, entity.y)) {
        entity.x = clear->x;
        entity.y = clear->y;
    }

    entity.resting = 0;
}

}  // namespace

ObjectId vehicle_of(const MatchState& match, const Worm& worm) {
    const SlotList& list = match.world.layers[static_cast<std::size_t>(Layer::VEHICLES)];
    for (std::size_t index = 0; index < list.size(); ++index) {
        const Vehicle* const vehicle = vehicle_at(match, list[index]);
        if (vehicle != nullptr && std::cmp_equal(vehicle->block.team, worm.block.team) &&
            std::cmp_equal(vehicle->block.worm, worm.block.slot)) {
            return list[index];
        }
    }

    return NO_OBJECT;
}

ObjectId vehicle_in_reach(const MatchState& match, const Worm& worm) {
    const EntityBlock& entity = worm.entity.block;
    const SlotList& list = match.world.layers[static_cast<std::size_t>(Layer::VEHICLES)];
    ObjectId nearest = NO_OBJECT;
    std::int32_t least = std::numeric_limits<std::int32_t>::max();
    for (std::size_t index = 0; index < list.size(); ++index) {
        const Vehicle* const vehicle = vehicle_at(match, list[index]);
        if (vehicle == nullptr || vehicle->block.wrecked != 0 || vehicle->block.parachute != 0 ||
            vehicle->entity.block.drowned != 0) {
            continue;
        }

        // From its body, not its middle.
        const VehicleTraits& traits = traits_of(vehicle->block.kind);
        const std::int32_t way = (vehicle->entity.block.x - entity.x).whole();
        const std::int32_t across = std::max(wrapping_abs(way) - traits.width / 2, 0);
        const std::int32_t up =
            std::max(wrapping_abs((vehicle->entity.block.y - entity.y).whole()) - traits.height / 2, 0);
        // One the worm faces comes before any behind it.
        const std::int32_t behind = way * worm.block.facing < 0 ? traits.reach * 2 : 0;
        if (across <= traits.reach && up <= traits.reach && across + up + behind < least) {
            nearest = list[index];
            least = across + up + behind;
        }
    }

    return nearest;
}

bool may_climb_in(const MatchState& match, const Worm& worm) {
    const WormBlock& block = worm.block;
    if (block.has_turn == 0 || block.active == 0 || block.shots > 0 || block.repeat_count != 0 ||
        block.rope_flying != 0) {
        return false;
    }

    const WormRecord& record = worm_record(match, block.team, block.slot);
    if (record.health <= 0 || record.turn_running != 0) {
        return false;
    }

    switch (state_of(worm)) {
    case WormState::IDLE:
    case WormState::IDLE_BLOCKED:
    case WormState::STUCK:
    case WormState::WALKING:
    case WormState::AIMING:
        return true;
    default:
        return false;
    }
}

void climb_key(Worm& worm, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    if (!match.setup.bt.vehicles.any()) {
        return;
    }

    if (state_of(worm) == WormState::RIDING) {
        if (worm.block.has_turn != 0 && worm.block.active != 0) {
            climb_out(worm, delivery);
        }

        return;
    }

    if (const ObjectId id = vehicle_in_reach(match, worm); id != NO_OBJECT && may_climb_in(match, worm)) {
        climb_in(worm, id, delivery);
    }
}

void climb_out(Worm& worm, MatchDelivery& delivery) {
    queue_bt_sound(delivery, worm.entity.block, ids::BtSound::VEHICLE_HATCH);
    leave(worm, delivery);
    set_state(worm, WormState::IDLE, delivery);
    step_clear(worm, delivery);
}

void throw_out(Worm& worm, MatchDelivery& delivery) {
    leave(worm, delivery);
    const std::int32_t facing = worm.block.facing;
    set_state(worm, WormState::FLYING, delivery);
    step_clear(worm, delivery);
    worm.entity.block.speed_x = Fixed::from_raw(math::wrapping_mul(-facing, THROWN_BACK.raw()));
    worm.entity.block.speed_y = THROWN_UP;
}

void enter_riding(Worm& worm) {
    EntityBlock& entity = worm.entity.block;
    entity.settle_hold = 1;
    entity.targetable = 0;
    entity.collides_with = 0;
    entity.speed_x = {};
    entity.speed_y = {};
    entity.accelerated = 0;
    entity.active_this_tick = 0;
    entity.drowned = 0;
    entity.resting = 1;
}

void leave_riding(Worm& worm) {
    EntityBlock& entity = worm.entity.block;
    entity.settle_hold = 0;
    entity.targetable = 1;
    entity.collides_with = worm.block.saved_collides_with;
}

void riding_keys(Worm& worm, MatchDelivery& delivery) {
    const WormBlock& block = worm.block;
    if (block.has_turn == 0 || block.active == 0) {
        return;
    }

    const std::int32_t steer = static_cast<std::int32_t>(block.right_held) - static_cast<std::int32_t>(block.left_held);
    const std::int32_t lift = static_cast<std::int32_t>(block.up_held) - static_cast<std::int32_t>(block.down_held);
    if (steer == 0 && lift == 0) {
        return;
    }

    with_vehicle(worm, delivery, [steer, lift](Vehicle& vehicle, MatchDelivery&) {
        vehicle.block.steer = steer;
        vehicle.block.lift = lift;
    });
}

void riding_fire_key(Worm& worm, MatchDelivery& delivery) {
    if (worm.block.has_turn != 0 && worm.block.active != 0) {
        with_vehicle(worm, delivery, [](Vehicle& vehicle, MatchDelivery& own) { fire_vehicle(vehicle, own); });
    }
}

void riding_jump_key(Worm& worm, MatchDelivery& delivery) {
    if (worm.block.has_turn != 0 && worm.block.active != 0) {
        with_vehicle(worm, delivery, [](Vehicle& vehicle, MatchDelivery& own) { jump_vehicle(vehicle, own); });
    }
}

bool start_mounted_shot(Worm& worm, VehicleKind kind, std::int32_t limit, bool runs, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    WormBlock& block = worm.block;
    WormRecord& record = record_of(match, worm);
    if (block.has_turn == 0 || block.active == 0 || record.health <= 0 || record.turn_running != 0 ||
        block.shots >= limit || !holds_kind(match.setup, std::to_underlying(weapon_of(kind))) ||
        match.objects.get<Manager>(match.objects.root()).turn.retreat_active != 0) {
        return false;
    }

    if (block.shots <= 0) {
        block.shots = 0;
        match.bt.mounted_hurt = {};
        match.bt.mounted_most = mounted_most(kind);
    }

    ++block.shots;
    block.shot_limit = limit;
    block.burst_shots = 1;
    block.burst_length = 1;
    mark_turn_ready(match);
    send_manager(delivery, WeaponUsed{.team = static_cast<std::int32_t>(block.team),
                                      .worm = static_cast<std::int32_t>(block.slot),
                                      // A shell short of its last would be the worm's end of turn.
                                      .shots = block.shots,
                                      .shot_limit = block.shots,
                                      .burst_shots = 1,
                                      .burst_length = 1,
                                      .repeats_pending = 0,
                                      .weapon = weapon_of(kind)});
    if (runs) {
        record.turn_running = 1;
    }

    return true;
}

void end_mounted_shot(Worm& worm, VehicleKind kind, MatchDelivery& delivery) {
    WormBlock& block = worm.block;
    if (block.shots <= 0) {
        return;
    }

    record_of(delivery.context(), worm).turn_running = 0;
    block.shots = 0;
    block.shot_limit = 0;
    block.weapon = 0;
    send_manager(delivery, WeaponPutAway{.team = static_cast<std::int32_t>(block.team),
                                         .worm = static_cast<std::int32_t>(block.slot),
                                         .weapon = weapon_of(kind)});
}

void stop_mounted_shot(Worm& worm, MatchDelivery& delivery) {
    std::optional<VehicleKind> kind;
    with_vehicle(worm, delivery, [&kind](Vehicle& vehicle, MatchDelivery& own) {
        kind = vehicle.block.kind;
        if (vehicle.block.action == VehicleAction::DRILL) {
            stop_digging_sound(own);
        }

        vehicle.block.action = VehicleAction::NONE;
        vehicle.block.action_frames = 0;
        vehicle.block.shots_left = 0;
        vehicle.block.boring = 0;
    });
    if (kind) {
        end_mounted_shot(worm, *kind, delivery);
    }
}

std::int32_t mounted_most(VehicleKind kind) {
    // W.M.D's, but for the Mech's slam and the Sniper Rifle, whose one hit is
    // all they do.
    switch (kind) {
    case VehicleKind::TANK:
        return 96;
    case VehicleKind::HELICOPTER:
        return 50;
    case VehicleKind::DRILL_BOAT:
        return 60;
    case VehicleKind::ROCKET_CAR:
        return 45;
    case VehicleKind::MACHINE_GUN:
        return 75;
    case VehicleKind::MORTAR:
        return 90;
    case VehicleKind::DUBSTEP_GUN:
        return 70;
    default:
        return 0;
    }
}

std::int32_t mounted_hit(MatchState& match, const WormBlock& block, std::int32_t hit) {
    if (match.bt.mounted_most <= 0) {
        return hit;
    }

    std::uint8_t& taken = match.bt.mounted_hurt.at(block.team - 1).at(block.slot - 1);
    const std::int32_t left = std::clamp(hit, 0, match.bt.mounted_most - taken);
    taken = static_cast<std::uint8_t>(taken + left);
    return left;
}

void forget_mounted_hits(MatchState& match) {
    match.bt.mounted_most = 0;
    match.bt.mounted_hurt = {};
}

}  // namespace wh::sim
