// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/pointed.hh>

#include <manager/turn.hh>
#include <match/camera.hh>
#include <match/draws.hh>
#include <match/send.hh>
#include <teams/team_records.hh>
#include <weapons/electromagnet.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>
#include <weapons/weapon_settings.hh>
#include <world/entities.hh>
#include <worms/worm.hh>
#include <worms/worm_pickup.hh>
#include <worms/worm_revival.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/bt_match.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <variant>
#include <vector>

namespace wh::sim {

namespace {

using ObjectNode = ObjectTree<Kind>::Node;

using math::Fixed;

// Worms already on their way out, which none of them touches.
constexpr std::array GONE_STATES{WormState::AWAITING_SPAWN, WormState::FALLEN,   WormState::OFF_SIDE,
                                 WormState::LANDED_DEAD,    WormState::DROWNING, WormState::DEAD};

constexpr std::int32_t HELD_PHYSICS_FRAMES = 12;

// The nearest object to (x, y) within reach that `wanted` takes, the first of
// two as near, or no_object.
template <typename Wanted>
ObjectId nearest(const MatchState& match, Fixed x, Fixed y, const Wanted& wanted) {
    ObjectId found = NO_OBJECT;
    std::int64_t best = (std::int64_t{POINTED_REACH} * POINTED_REACH) + 1;
    for (std::size_t index = 0; index < match.world.entities.size(); ++index) {
        const ObjectId id = match.world.entities[index];
        const auto* const node = match.objects.find(id);
        if (node == nullptr || node->removed || !wanted(*node)) {
            continue;
        }

        const EntityBlock& at = entity_of(match, id)->block;
        const std::int64_t dx = std::int64_t{at.x.whole()} - x.whole();
        const std::int64_t dy = std::int64_t{at.y.whole()} - y.whole();
        if (const std::int64_t square = (dx * dx) + (dy * dy); square < best) {
            found = id;
            best = square;
        }
    }

    return found;
}

ObjectId enemy_at(const MatchState& match, std::uint32_t team, Fixed x, Fixed y) {
    return nearest(match, x, y, [&](const ObjectNode& node) {
        const auto* const worm = std::get_if<Worm>(&node.kind);
        return worm != nullptr && !std::ranges::contains(GONE_STATES, worm_state_of(worm->entity.block)) &&
               alliance_of(match, worm->block.team) != alliance_of(match, team);
    });
}

// The weapons the team's side has a few of, in the panel's order: an endless
// supply is not worth stealing from.
std::vector<Weapon> loot_of(const MatchState& match, std::uint32_t team) {
    std::vector<Weapon> loot;
    const auto alliance = static_cast<std::size_t>(alliance_of(match, team));
    for (std::size_t kind = 1; kind < ids::ALL_WEAPON_COUNT; ++kind) {
        const Weapon weapon = weapon_kind(kind);
        // Past the Select Worm a match keeps amounts, not weapons, up to
        // Bait & Tackle's first.
        const bool carried = ids::bt_weapon(weapon) || weapon < Weapon::DAMAGEX2;
        if (carried && ammo_count(match, alliance, weapon) > 0) {
            loot.push_back(weapon);
        }
    }

    return loot;
}

// What the bolt sets off or breaks takes a blow.
void smite(ObjectId id, const Projectile& projectile, MatchDelivery& delivery) {
    send_to(delivery, id,
            Push{.kind = PushKind::DRAGON_BALL,
                 .x = projectile.block.launch.target_x,
                 .y = projectile.block.launch.target_y,
                 .dx = 0,
                 .dy = 0,
                 .damage = LIGHTNING_DAMAGE,
                 .team = projectile.block.launch.team});
}

bool struck_by_lightning(const ObjectNode& node) {
    if (const auto* const worm = std::get_if<Worm>(&node.kind)) {
        return !std::ranges::contains(GONE_STATES, worm_state_of(worm->entity.block));
    }

    if (const auto* const shot = std::get_if<Projectile>(&node.kind)) {
        const Flight flight = shot->block.shot.flight;
        return flight == Flight::SENTRY_ARMED || flight == Flight::TOTEM_STANDING || flight == Flight::MAGNET_STANDING;
    }

    return std::holds_alternative<Gravestone>(node.kind) || std::holds_alternative<Mine>(node.kind) ||
           std::holds_alternative<Crate>(node.kind) || std::holds_alternative<OilDrum>(node.kind);
}

void strike(const Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const LaunchParams& launch = projectile.block.launch;
    const ObjectId id = nearest(match, launch.target_x, launch.target_y, struck_by_lightning);
    if (id == NO_OBJECT) {
        return;
    }

    auto& kind = match.objects.at(id).kind;
    if (auto* const worm = std::get_if<Worm>(&kind)) {
        WormRecord& record = record_of(match, *worm);
        if (record.health > 0) {
            record.health = math::wrapping_add(record.health, LIGHTNING_HEALTH);
        }

        worm->block.poison = 0;
        worm->block.poisoned_by = 0;
        worm->block.poison_applied = 0;
        return;
    }

    if (std::holds_alternative<Gravestone>(kind)) {
        revive_worm(delivery, id, LIGHTNING_HEALTH);
        return;
    }

    auto* const shot = std::get_if<Projectile>(&kind);
    if (shot != nullptr && shot->block.shot.flight == Flight::SENTRY_ARMED) {
        shot->block.dig_time = launch.team;
        return;
    }

    if (shot != nullptr && shot->block.shot.flight == Flight::MAGNET_STANDING) {
        shot->block.fuse_left_ms = MAGNET_HEALTH;
        return;
    }

    smite(id, projectile, delivery);
}

// It does no more than this, and is not itself anywhere.
void keep_out_of_the_way(Projectile& projectile, MatchDelivery& delivery) {
    EntityBlock& entity = projectile.entity.block;
    entity.speed_x = {};
    entity.speed_y = {};
    entity.settle_hold = 1;
    hold_physics(delivery.context(), HELD_PHYSICS_FRAMES);
    set_focus(delivery.context(), projectile.block.launch.target_x, projectile.block.launch.target_y);
}

}  // namespace

bool pointed_target_fits(const MatchState& match, Flight flight, std::uint32_t team, Fixed x, Fixed y) {
    if (flight != Flight::MARK && flight != Flight::STEAL) {
        return true;
    }

    const ObjectId id = enemy_at(match, team, x, y);
    return id != NO_OBJECT &&
           (flight == Flight::MARK || !loot_of(match, match.objects.get<Worm>(id).block.team).empty());
}

bool points_at_nothing(const MatchState& match, const WeaponDef& weapon, const WormBlock& worm) {
    return match.setup.bt.on && weapon.aim_style == AimStyle::TARGETED &&
           !pointed_target_fits(match, drop_shots(strike_settings(weapon)).first_shot.flight, worm.team,
                                Fixed::from_raw(worm.target_x), Fixed::from_raw(worm.target_y));
}

bool mark_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const LaunchParams& launch = projectile.block.launch;
    keep_out_of_the_way(projectile, delivery);
    const ObjectId id = enemy_at(match, static_cast<std::uint32_t>(launch.team), launch.target_x, launch.target_y);
    if (id != NO_OBJECT) {
        const WormBlock& worm = match.objects.get<Worm>(id).block;
        match.bt.marks.at(worm.team - 1).at(worm.slot - 1) = turn_number(match) + 1;
        queue_bt_sound(delivery, entity_of(match, id)->block, ids::BtSound::MARK_SET);
    }

    return false;
}

bool steal_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const LaunchParams& launch = projectile.block.launch;
    keep_out_of_the_way(projectile, delivery);
    const auto thief = static_cast<std::uint32_t>(launch.team);
    const ObjectId id = enemy_at(match, thief, launch.target_x, launch.target_y);
    if (id == NO_OBJECT) {
        return false;
    }

    const std::uint32_t victim = match.objects.get<Worm>(id).block.team;
    const std::vector<Weapon> loot = loot_of(match, victim);
    if (loot.empty()) {
        return false;
    }

    const Weapon taken = loot.at((draw_match_random(match) & 0xFFFFU) % loot.size());
    --ammo_count(match, static_cast<std::size_t>(alliance_of(match, victim)), taken);
    receive_weapon(delivery, thief, static_cast<std::uint32_t>(launch.worm), 1, taken);
    queue_bt_sound(delivery, entity_of(match, id)->block, ids::BtSound::STEAL);
    return false;
}

std::int32_t marked_hit(MatchState& match, const WormBlock& worm, std::int32_t hit) {
    if (!match.setup.bt.on) {
        return hit;
    }

    std::int32_t& mark = match.bt.marks.at(worm.team - 1).at(worm.slot - 1);
    const std::int32_t now = turn_number(match) + 1;
    if (mark > 0 && mark < now) {
        mark = -now;
    }

    if (mark == -now) {
        return math::wrapping_mul(hit, MARKED_TIMES);
    }

    // The attack that spent it is over.
    mark = std::max(mark, 0);
    return hit;
}

bool lightning_frame(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    keep_out_of_the_way(projectile, delivery);
    if (++block.dig_time == LIGHTNING_STRIKES_IN) {
        // Heard where it strikes.
        EntityBlock at = projectile.entity.block;
        at.x = block.launch.target_x;
        at.y = block.launch.target_y;
        queue_bt_sound(delivery, at, ids::BtSound::LIGHTNING);
        strike(projectile, delivery);
    }

    return block.dig_time < LIGHTNING_FRAMES;
}

}  // namespace wh::sim
