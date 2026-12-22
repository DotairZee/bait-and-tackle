// SPDX-License-Identifier: GPL-3.0-or-later
// A match for tests of Bait & Tackle's weapons from Worms Reloaded and Worms
// W.M.D: a small field of land with two teams, the weapons as its matches
// have them, and what they let go, blew up and sounded.
#pragma once

#include <setup/bt_weapon_defaults.hh>
#include <setup/weapon_defaults.hh>
#include <weapons/air_strike.hh>
#include <weapons/projectile.hh>
#include <weapons/weapon_settings.hh>
#include <world/entities.hh>
#include <world/explosions.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/events/explosion_effects.hh>
#include <wh/sim/events/sound.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/gas_cloud.hh>
#include <wh/sim/state/projectile.hh>

#include <support/match_checks.hh>
#include <support/raw_payload.hh>
#include <support/test_world.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <utility>
#include <variant>
#include <vector>

namespace wh::sim::testing {

inline constexpr std::int32_t SIDE = 512;
inline constexpr std::int32_t GROUND = 200;

// The weapons as a Bait & Tackle match has them.
[[nodiscard]] inline const WeaponDef& weapon_of(Weapon kind) {
    static const auto TABLE = [] {
        const auto wa = std::make_unique<std::array<WeaponDef, WEAPON_COUNT>>();
        auto bt = std::make_unique<std::array<WeaponDef, ids::BT_KIND_COUNT>>();
        setup::weapon_defaults::fill_defaults(*wa, {});
        setup::weapon_defaults::fill_bt_defaults(*bt, *wa, {});
        return bt;
    }();
    return (*TABLE)[ids::bt_weapon_index(kind)];
}

// The shot a weapon called down on a point drops.
[[nodiscard]] inline ShotSet dropped(Weapon kind) { return drop_shots(strike_settings(weapon_of(kind))); }

// A match 512 pixels square, land from row 200 down, the water below it, a
// tunnel's cut 19 by 18 pixels, and teams 1 and 2 with a worm each.
class Field : public TestWorld {
public:
    Field(std::initializer_list<int> worms_per_team = {1, 1}) : TestWorld(worms_per_team) {
        EventListener listener{};
        listener.keys = {.first = 0, .second = 25};
        launcher = state.objects.add(root, listener);
        for (std::size_t slot = 0; slot < 8; ++slot) {
            state.data.handles.free_slots.at(slot) = static_cast<std::uint32_t>(slot) + 1;
        }

        state.data.handles.free_slot_count = 8;
        state.settings.entity_friction = 0x10000;
        state.setup.bt.on = true;
        state.setup.map_width = SIDE;
        state.setup.side_limit = 2000;
        state.landscape.mask = empty_mask(SIDE, SIDE);
        solid(0, GROUND, SIDE, SIDE);
        state.landscape.clip_right = SIDE;
        state.landscape.clip_bottom = SIDE;
        CollisionShape cut = solid_shape(19, 18);
        cut.hot_x = 9;
        cut.hot_y = 9;
        state.setup.landscape_cuts[1] = cut;
        state.data.frame.water_level = SIDE;
        state.data.random.match_random = 0x1234;
        state.data.teams.teams[0].active_worm = 1;
        state.data.teams.teams[1].active_worm = 1;
        place_worm(1, 1, 30, GROUND - 1);
        place_worm(2, 1, 480, GROUND - 1);
    }

    ObjectId launcher = NO_OBJECT;

    [[nodiscard]] static LaunchParams launch_at(std::int32_t x, std::int32_t y) {
        LaunchParams launch{};
        launch.team = 1;
        launch.worm = 1;
        launch.x = px(x);
        launch.y = px(y);
        launch.bounce = 30;
        launch.fuse_ms = 3000;
        launch.target_x = px(x);
        launch.target_y = px(y);
        return launch;
    }

    // A shot let go under the launcher; NO_OBJECT when none was.
    ObjectId drop(ShotSet shots, const LaunchParams& launch) {
        shots.shape = static_cast<std::int32_t>(PIXEL_SHAPE);
        const std::size_t before = state.objects.size();
        call(worm_id(1, 1),
             [&](auto&, MatchDelivery& delivery) { drop_projectile(delivery, launcher, shots, launch); });
        return state.objects.size() > before ? std::prev(state.objects.end())->id : NO_OBJECT;
    }

    Projectile& projectile(ObjectId id) { return state.objects.get<Projectile>(id); }

    ProjectileBlock& block(ObjectId id) { return projectile(id).block; }

    [[nodiscard]] Flight flight(ObjectId id) { return block(id).shot.flight; }

    bool gone(ObjectId id) { return state.objects.at(id).removed; }

    // One frame of it, the match's number moved on. A worm may be struck once
    // more in each.
    void frame(ObjectId id) {
        ++state.data.frame.frame;
        for (auto& node : state.objects) {
            if (auto* const struck = std::get_if<Worm>(&node.kind)) {
                struck->block.struck_this_frame = 0;
            }
        }

        deliver(id, Message{.id = MessageId::FRAME});
    }

    void fire_key(ObjectId id, std::int32_t team = 1) {
        deliver(id, Message{.id = MessageId::DETONATE, .payload = payload_of({team}), .size = PAYLOAD_SIZE});
    }

    bool hit(ObjectId id, ObjectId other, HitSide side) {
        bool counted = false;
        with_delivery([&](MatchDelivery& delivery) { counted = confirm_hit(delivery, id, other, side); });
        return counted;
    }

    [[nodiscard]] bool land(std::int32_t x, std::int32_t y) const {
        const CollisionMask& mask = state.landscape.mask;
        const std::size_t at = (static_cast<std::size_t>(y) * mask.stride) + static_cast<std::size_t>(x / 8);
        return ((mask.rows[at] >> (x % 8)) & 1U) != 0;
    }

    [[nodiscard]] std::int32_t health(std::size_t team) const {
        return state.data.teams.teams.at(team - 1).worms[0].health;
    }

    // The gas clouds in the match.
    std::vector<GasCloudBlock> clouds() {
        std::vector<GasCloudBlock> found;
        for (const auto& object : state.objects) {
            if (const auto* cloud = std::get_if<GasCloud>(&object.kind); cloud != nullptr && !object.removed) {
                found.push_back(cloud->block);
            }
        }

        return found;
    }

    // The projectiles in the match, oldest first.
    std::vector<ObjectId> shots() {
        std::vector<ObjectId> found;
        for (const auto& object : state.objects) {
            if (std::holds_alternative<Projectile>(object.kind) && !object.removed) {
                found.push_back(object.id);
            }
        }

        return found;
    }
};

[[nodiscard]] inline std::size_t queued(const Field& field, ids::BtSound sound) {
    return static_cast<std::size_t>(
        std::ranges::count(field.events.told<SoundQueued>(), ids::Sound{ids::bt_effect(sound)}, &SoundQueued::sound));
}

// Where across the explosions so far were, in order.
[[nodiscard]] inline std::vector<std::int32_t> blasts_of(const Field& field) {
    std::vector<std::int32_t> across;
    for (const ExplosionEffects& shown : field.events.told<ExplosionEffects>()) {
        across.push_back(shown.blast.x.whole());
    }

    return across;
}

inline void next_turn(Field& field, std::uint32_t team) {
    ++field.manager().turn.turn_number;
    field.manager().turn.team = team;
}

inline void end_turn(Field& field) { field.manager().turn.team = 0; }

// The first turn, team 1's.
[[nodiscard]] inline Field in_play() {
    Field field;
    next_turn(field, 1);
    return field;
}

// A weapon's shot at rest on the land at (x, GROUND - 1), its next frame's
// setting up done.
inline ObjectId left_at(Field& field, Weapon kind, std::int32_t x, std::int32_t fuse_ms = 3000,
                        std::int32_t bounce = 30, std::int32_t team = 1) {
    LaunchParams launch = Field::launch_at(x, GROUND - 1);
    launch.fuse_ms = fuse_ms;
    launch.bounce = bounce;
    launch.team = team;
    const ObjectId id = field.drop(weapon_settings<LaunchSettings>(weapon_of(kind)).shots, launch);
    if (id == NO_OBJECT) {
        return id;
    }

    EntityBlock& entity = field.projectile(id).entity.block;
    entity.speed_x = {};
    entity.speed_y = {};
    set_shot_state(entity, ProjectileState::EXPLODING);
    field.frame(id);
    return id;
}

// The strike of one drop at (x, y) called by team 1's worm.
inline ObjectId pointed_at(Field& field, Weapon kind, std::int32_t x, std::int32_t y) {
    return field.drop(dropped(kind), Field::launch_at(x, y));
}

inline void push(Field& field, ObjectId id, std::int32_t damage) {
    field.deliver(id, Message{.id = MessageId::PUSH,
                              .payload = payload_of({std::to_underlying(PushKind::DRAGON_BALL), 0, 0, 0, 0, damage, 2}),
                              .size = PAYLOAD_SIZE});
}

}  // namespace wh::sim::testing
