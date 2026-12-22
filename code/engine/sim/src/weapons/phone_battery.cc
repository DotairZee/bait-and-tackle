// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/phone_battery.hh>

#include <manager/turn.hh>
#include <match/camera.hh>
#include <match/send.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>
#include <world/entities.hh>
#include <worms/worm.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/messages/push.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <variant>

namespace wh::sim {

namespace {

// Worms already on their way out, which it passes over.
constexpr std::array GONE_STATES{WormState::AWAITING_SPAWN, WormState::FALLEN,   WormState::OFF_SIDE,
                                 WormState::LANDED_DEAD,    WormState::DROWNING, WormState::DEAD};

constexpr std::uint32_t TEAMS_A_WORD = 3;
constexpr std::uint32_t WORMS_A_TEAM = 8;
constexpr std::int32_t HELD_PHYSICS_FRAMES = 12;
// A shocked worm hops.
constexpr std::int32_t HOP = -0x18000;

std::int32_t& shocked_word(ProjectileBlock& block, const Worm& worm) {
    return worm.block.team <= TEAMS_A_WORD ? block.homing_speed_x : block.homing_speed_y;
}

std::uint32_t shocked_bit(const Worm& worm) {
    return 1U << (((worm.block.team - 1) % TEAMS_A_WORD * WORMS_A_TEAM) + worm.block.slot - 1);
}

// The nearest worm it has not shocked within reach of its last, or no_object.
ObjectId next_worm(ProjectileBlock& block, const MatchState& match) {
    ObjectId nearest = NO_OBJECT;
    std::int64_t nearest_square = std::int64_t{BATTERY_REACH} * BATTERY_REACH;
    for (const auto& node : match.objects) {
        const auto* const worm = std::get_if<Worm>(&node.kind);
        if (worm == nullptr || node.removed || std::ranges::contains(GONE_STATES, worm_state_of(worm->entity.block)) ||
            (static_cast<std::uint32_t>(shocked_word(block, *worm)) & shocked_bit(*worm)) != 0) {
            continue;
        }

        const std::int64_t dx = std::int64_t{worm->entity.block.x.whole()} - block.dig_x.whole();
        const std::int64_t dy = std::int64_t{worm->entity.block.y.whole()} - block.dig_y.whole();
        const std::int64_t square = (dx * dx) + (dy * dy);
        if (square <= nearest_square && (nearest == NO_OBJECT || square < nearest_square)) {
            nearest = node.id;
            nearest_square = square;
        }
    }

    return nearest;
}

}  // namespace

void short_circuit(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    block.shot.flight = Flight::BATTERY_LIVE;
    block.dig_frames = BATTERY_REST_FRAMES;
    block.surfaced = 0;
    block.homing_speed_x = 0;
    block.homing_speed_y = 0;
    block.dig_x = projectile.entity.block.x;
    block.dig_y = projectile.entity.block.y;
    block.dig_speed_x = block.dig_x;
    block.dig_speed_y = block.dig_y;
    start_flight_sound(delivery, projectile.entity.block, bt_looping_sound_id(ids::BtSound::BATTERY_FIZZ));
}

bool battery_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    if (projectile.entity.block.drowned != 0) {
        return false;
    }

    stand_on_land(match, projectile);
    hold_physics(match, HELD_PHYSICS_FRAMES);
    set_focus(match, block.dig_x, block.dig_y);
    if (--block.dig_frames > 0) {
        return true;
    }

    const ObjectId id = block.surfaced < BATTERY_SHOCKS ? next_worm(block, match) : NO_OBJECT;
    if (id == NO_OBJECT) {
        return false;
    }

    const Worm& worm = match.objects.get<Worm>(id);
    std::int32_t& shocked = shocked_word(block, worm);
    shocked = static_cast<std::int32_t>(static_cast<std::uint32_t>(shocked) | shocked_bit(worm));
    block.dig_speed_x = block.dig_x;
    block.dig_speed_y = block.dig_y;
    block.dig_x = worm.entity.block.x;
    block.dig_y = worm.entity.block.y;
    block.dig_frames = BATTERY_SHOCK_FRAMES;
    const std::int32_t damage = BATTERY_FIRST_DAMAGE - (BATTERY_DAMAGE_STEP * block.surfaced);
    ++block.surfaced;
    queue_bt_sound(delivery, worm.entity.block, ids::BtSound::BATTERY_ZAP);
    send_to(delivery, id,
            Push{.kind = PushKind::DRAGON_BALL,
                 .x = block.dig_speed_x,
                 .y = block.dig_speed_y,
                 .dx = 0,
                 .dy = HOP,
                 .damage = damage,
                 .team = block.launch.team});
    return true;
}

}  // namespace wh::sim
