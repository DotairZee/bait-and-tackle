// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/pointed.hh>

#include <manager/turn.hh>
#include <match/camera.hh>
#include <match/draws.hh>
#include <match/registry.hh>
#include <match/send.hh>
#include <teams/team_records.hh>
#include <weapons/electromagnet.hh>
#include <weapons/emp.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>
#include <weapons/weapon_settings.hh>
#include <weapons/worms_at_hand.hh>
#include <world/collision.hh>
#include <world/entities.hh>
#include <world/line.hh>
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
        return worm != nullptr && in_play(*worm) && alliance_of(match, worm->block.team) != alliance_of(match, team);
    });
}

// A worm of the team other than `except`, its slot or 0.
ObjectId mate_at(const MatchState& match, std::uint32_t team, std::uint32_t except, Fixed x, Fixed y) {
    return nearest(match, x, y, [&](const ObjectNode& node) {
        const auto* const worm = std::get_if<Worm>(&node.kind);
        return worm != nullptr && in_play(*worm) && worm->block.team == team && worm->block.slot != except;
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
        return in_play(*worm);
    }

    if (const auto* const shot = std::get_if<Projectile>(&node.kind)) {
        const Flight flight = shot->block.shot.flight;
        return flight == Flight::SENTRY_ARMED || flight == Flight::TOTEM_STANDING ||
               flight == Flight::MAGNET_STANDING || flight == Flight::SWITCHED_OFF;
    }

    return std::holds_alternative<Gravestone>(node.kind) || std::holds_alternative<Mine>(node.kind) ||
           std::holds_alternative<Crate>(node.kind) || std::holds_alternative<OilDrum>(node.kind) ||
           std::holds_alternative<Vehicle>(node.kind);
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
    // Lightning wakes what an E.M.P. Grenade put out.
    if (shot != nullptr && shot->block.shot.flight == Flight::SWITCHED_OFF) {
        wake_up(*shot);
        return;
    }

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

// No land where the oil drum's middle and sides would be.
bool room_for_drum(const MatchState& match, Fixed x, Fixed y) {
    constexpr std::array ACROSS{-6, 0, 6};
    constexpr std::array DOWN{-8, 0, 8};
    return std::ranges::none_of(ACROSS, [&](std::int32_t across) {
        return std::ranges::any_of(
            DOWN, [&](std::int32_t down) { return landscape_solid(match, x.whole() + across, y.whole() + down); });
    });
}

// The worm is where the other was, and falls if there is no land there any
// more.
void put_at(MatchState& match, ObjectId id, const EntityBlock& place) {
    EntityBlock& entity = entity_of(match, id)->block;
    const std::uint32_t layers = entity.collides_with;
    entity.collides_with = 0;
    static_cast<void>(move_to(match, id, place.x, place.y));
    entity.collides_with = layers;
    entity.speed_x = {};
    entity.speed_y = {};
    entity.resting = 0;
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

// The team's worm in play, 0 for none.
std::uint32_t active_worm_of(const MatchState& match, std::uint32_t team) {
    return team == 0 ? 0 : match.data.teams.teams.at(team - 1).active_worm;
}

}  // namespace

bool pointed_target_fits(const MatchState& match, Flight flight, std::uint32_t team, Fixed x, Fixed y) {
    switch (flight) {
    case Flight::SWAP:
        return mate_at(match, team, active_worm_of(match, team), x, y) != NO_OBJECT;
    case Flight::SHIELD:
        return mate_at(match, team, 0, x, y) != NO_OBJECT;
    case Flight::MONKEY:
        return room_for_drum(match, x, y);
    case Flight::MARK:
    case Flight::STEAL:
        break;
    default:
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

bool swap_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const LaunchParams& launch = projectile.block.launch;
    keep_out_of_the_way(projectile, delivery);
    const ObjectId self = find_worm(match.objects, launch.team, launch.worm);
    const ObjectId other = mate_at(match, static_cast<std::uint32_t>(launch.team),
                                   static_cast<std::uint32_t>(launch.worm), launch.target_x, launch.target_y);
    if (self == NO_OBJECT || other == NO_OBJECT) {
        return false;
    }

    const EntityBlock here = entity_of(match, self)->block;
    const EntityBlock there = entity_of(match, other)->block;
    put_at(match, self, there);
    put_at(match, other, here);
    queue_bt_sound(delivery, here, ids::BtSound::TELEPORT_ZAP);
    queue_bt_sound(delivery, there, ids::BtSound::TELEPORT_ZAP);
    return false;
}

bool shield_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const LaunchParams& launch = projectile.block.launch;
    keep_out_of_the_way(projectile, delivery);
    const ObjectId id = mate_at(match, static_cast<std::uint32_t>(launch.team), 0, launch.target_x, launch.target_y);
    if (id != NO_OBJECT) {
        const WormBlock& worm = match.objects.get<Worm>(id).block;
        match.bt.shields.at(worm.team - 1).at(worm.slot - 1) = 1;
        queue_bt_sound(delivery, entity_of(match, id)->block, ids::BtSound::SHIELD_UP);
    }

    return false;
}

bool shielded(const MatchState& match, const WormBlock& worm) {
    return match.setup.bt.on && match.bt.shields.at(worm.team - 1).at(worm.slot - 1) != 0;
}

void drop_shield(MatchState& match, const WormBlock& worm) {
    if (match.setup.bt.on) {
        match.bt.shields.at(worm.team - 1).at(worm.slot - 1) = 0;
    }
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
