// SPDX-License-Identifier: GPL-3.0-or-later
// A match for tests of Bait & Tackle's vehicles and mounted guns: a field of
// land by the sea with a worm of each team, the vehicles' own shapes, and the
// worm of team 1 in its turn, whose keys a test holds.
#pragma once

#include <objects/vehicle.hh>
#include <setup/mounted_weapon_defaults.hh>
#include <setup/weapon_defaults.hh>
#include <world/physics.hh>
#include <worms/worm.hh>
#include <worms/worm_riding.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/sim/events/sound.hh>
#include <wh/sim/state/match_setup.hh>
#include <wh/sim/state/vehicle.hh>
#include <wh/sim/vehicles.hh>

#include <support/bt_field.hh>
#include <support/match_checks.hh>
#include <support/test_world.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

namespace wh::sim::testing {

inline constexpr std::int32_t FIELD_WIDTH = 1200;
inline constexpr std::int32_t FIELD_HEIGHT = 600;
inline constexpr std::int32_t MEADOW = 400;  // the land's top
inline constexpr std::int32_t SHORE = 900;   // where it ends
inline constexpr std::int32_t SEA = 500;     // the water's level

// The keys a worm's player holds for a frame.
struct HeldKeys {
    bool left = false;
    bool right = false;
    bool up = false;
    bool down = false;
};

class Garage : public Field {
public:
    Garage() {
        state.setup.bt.vehicles = {.vehicles = 1, .guns = 1};
        state.setup.map_width = FIELD_WIDTH;
        state.setup.side_limit = 4000;
        state.setup.map_height = FIELD_HEIGHT;
        state.landscape.mask = empty_mask(FIELD_WIDTH, FIELD_HEIGHT);
        state.landscape.clip_right = FIELD_WIDTH;
        state.landscape.clip_bottom = FIELD_HEIGHT;
        solid(0, MEADOW, SHORE, FIELD_HEIGHT);
        state.data.frame.water_level = SEA;
        state.data.frame.lowest_spawn_y = SEA + 200;
        state.data.frame.movement_speed = 1;
        state.world.water.water_level = SEA;
        state.world.water.gravity = 0x3D70;
        for (std::size_t kind = 0; kind < VEHICLE_KINDS; ++kind) {
            const VehicleTraits& traits = traits_of(static_cast<VehicleKind>(kind));
            state.setup.shapes.at(FIRST_VEHICLE_SHAPE + kind) = body(traits.width, traits.height);
        }

        const std::int32_t round = traits_of(VehicleKind::DRILL_BOAT).height;
        state.setup.shapes.at(BORING_SHAPE) = body(round, round);
        const auto wa = std::make_unique<std::array<WeaponDef, WEAPON_COUNT>>();
        setup::weapon_defaults::fill_defaults(*wa, {});
        setup::weapon_defaults::fill_mounted_defaults(state.setup.bt.weapons, *wa);

        // What explodes reaches the vehicles, which are the launcher's.
        state.objects.get<EventListener>(launcher).passes.at(static_cast<std::size_t>(MessageId::EXPLOSION)) = 1;
        place_worm(1, 1, 300, MEADOW - 1);
        place_worm(2, 1, 700, MEADOW - 1);
        worm(1, 1).block.saved_collides_with = layer_bit(Layer::LANDSCAPE);
        give_turn(1);
    }

    void give_turn(std::uint32_t number) {
        next_turn(*this, number);
        manager().turn.worm = 1;
        team(number).block.has_turn = 1;
        WormBlock& block = worm(number, 1).block;
        block.has_turn = 1;
        block.active = 1;
    }

    // One of `kind` standing on the land with its middle at `x`.
    ObjectId park(VehicleKind kind, std::int32_t x, std::int32_t y = MEADOW - 80) {
        return construct_vehicle(state, launcher, kind, px(x), px(y), false);
    }

    Vehicle& vehicle(ObjectId id) { return state.objects.get<Vehicle>(id); }

    VehicleBlock& ride(ObjectId id) { return vehicle(id).block; }

    EntityBlock& body_of(ObjectId id) { return vehicle(id).entity.block; }

    void climb(std::uint32_t number = 1) {
        call(worm_id(number, 1), [](auto& object, MatchDelivery& delivery) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
                climb_key(object, delivery);
            }
        });
    }

    // One of `kind` at `x` with team 1's worm in it.
    ObjectId board(VehicleKind kind, std::int32_t x = 300) {
        const ObjectId id = park(kind, x);
        entity(worm_id(1, 1)).x = px(x);
        entity(worm_id(1, 1)).y = body_of(id).y;
        climb();
        return id;
    }

    // `count` frames of the world and of it with its worm's keys held.
    void run(ObjectId id, std::int32_t count, const HeldKeys& keys = {}) {
        for (std::int32_t at = 0; at < count && !gone(id); ++at) {
            WormBlock& block = worm(1, 1).block;
            block.left_held = keys.left ? 1U : 0U;
            block.right_held = keys.right ? 1U : 0U;
            block.up_held = keys.up ? 1U : 0U;
            block.down_held = keys.down ? 1U : 0U;
            press([](Worm& worm, MatchDelivery& delivery) { riding_keys(worm, delivery); });
            with_delivery([](MatchDelivery& delivery) { run_physics(delivery); });
            if (!gone(id)) {
                frame(id);
            }
        }
    }

    void fire() {
        press([](Worm& worm, MatchDelivery& delivery) { riding_fire_key(worm, delivery); });
    }

    void jump() {
        press([](Worm& worm, MatchDelivery& delivery) { riding_jump_key(worm, delivery); });
    }

    [[nodiscard]] WormState state_of_worm(std::uint32_t number) { return state_of(worm(number, 1)); }

private:
    static CollisionShape body(std::int32_t width, std::int32_t height) {
        CollisionShape shape = solid_shape(width, height);
        shape.hot_x = width / 2;
        shape.hot_y = height / 2;
        return shape;
    }

    template <typename Act>
    void press(Act act) {
        call(worm_id(1, 1), [act](auto& object, MatchDelivery& delivery) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
                act(object, delivery);
            }
        });
    }
};

// How often a loop of `sound` was held, or let go with its volume at 0.
[[nodiscard]] inline std::size_t held(const Field& field, ids::BtSound sound) {
    return static_cast<std::size_t>(
        std::ranges::count(field.events.told<SoundHeld>(), ids::Sound{ids::bt_effect(sound)}, &SoundHeld::sound));
}

}  // namespace wh::sim::testing
