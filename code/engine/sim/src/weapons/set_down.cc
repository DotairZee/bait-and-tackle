// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/set_down.hh>

#include <match/send.hh>
#include <weapons/projectile.hh>
#include <weapons/projectile_sound.hh>
#include <world/entities.hh>
#include <world/explosions.hh>
#include <world/line.hh>

#include <wh/math/wrapping.hh>
#include <wh/sim/messages/blast_message.hh>
#include <wh/sim/messages/team_message.hh>
#include <wh/sim/state/manager.hh>

#include <cstdint>

namespace wh::sim {

namespace {

// It stands on land within this many pixels below its middle.
constexpr std::int32_t FOOT = 8;

bool land_below(const MatchState& match, const EntityBlock& entity) {
    for (std::int32_t below = 1; below <= FOOT; ++below) {
        if (landscape_solid(match, entity.x.whole(), entity.y.whole() + below)) {
            return true;
        }
    }

    return false;
}

}  // namespace

std::int32_t turn_number(const MatchState& match) {
    return match.objects.get<Manager>(match.objects.root()).turn.turn_number;
}

bool between_turns(const MatchState& match) { return match.objects.get<Manager>(match.objects.root()).turn.team == 0; }

std::int32_t coming_turn(const MatchState& match) {
    const std::int32_t turn = turn_number(match);
    return between_turns(match) ? math::wrapping_add(turn, 1) : turn;
}

void stay_as(Projectile& projectile, Flight flight, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    block.shot.flight = flight;
    block.dig_time = block.launch.team;
    stop_flight_sound(delivery);
    if (block.launch.team != 0) {
        send_manager(delivery, ProjectileGone{.team = block.launch.team});
        // Its team heard it was gone; what it does from here is its own.
        block.launch.team = 0;
    }
}

void stand_on_land(const MatchState& match, Projectile& projectile) {
    EntityBlock& entity = projectile.entity.block;
    if (!land_below(match, entity)) {
        entity.settle_hold = 0;
        return;
    }

    entity.speed_x = {};
    entity.speed_y = {};
    entity.spin = 0;
    entity.settle_hold = 1;
}

void go_off(Projectile& projectile) {
    projectile.block.shot.flight = Flight::BALLISTIC;
    projectile.block.fuse_left_ms = 0;
    projectile.entity.block.settle_hold = 0;
    set_shot_state(projectile.entity.block, ProjectileState::EXPLODING);
}

std::int32_t blast_on(Projectile& projectile, const Message& message, MatchDelivery& delivery) {
    const auto blast = decode<Explosion>(message);
    return blast_push(delivery, projectile.entity, blast.push_percent, blast.strength, blast.x, blast.y);
}

}  // namespace wh::sim
