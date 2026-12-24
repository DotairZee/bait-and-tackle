// SPDX-License-Identifier: GPL-3.0-or-later
// What setting off the team's walkers now would do.
#include <wh/bot/walkers.hh>

#include <wh/bot/judge.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/position.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

namespace wh::bot {

namespace {

using ids::Weapon;

// A blast about to go off: where, and its damage at its middle.
struct Blast {
    Place at;
    std::int32_t strength = 0;
};

// Whether the fire key throws `shot`'s rope, on the land or in the air.
bool throws_rope(const sim::ShotConfig& shot) {
    return shot.detonation == sim::Detonation::ACTS &&
           (shot.flight == sim::Flight::WALKING || shot.flight == sim::Flight::ROPE_SHEEP);
}

// The blast of `walker` set off where it is, if the fire key sets it off.
std::optional<Blast> blast_of(const sim::Projectile& walker) {
    // The blast is lowered by this share of its size, in halves of a percent.
    constexpr std::int32_t DROP_SHARE = 200;
    const sim::ShotConfig& shot = walker.block.shot;
    const bool explodes = shot.flight == sim::Flight::WALKING && shot.detonation == sim::Detonation::EXPLODES;
    if (walker.entity.block.drowned != 0 || (!explodes && !throws_rope(shot))) {
        return std::nullopt;
    }

    return Blast{
        .at = {.x = walker.entity.block.x.whole(),
               .y = walker.entity.block.y.whole() + (shot.explosion_drop_percent * shot.explosion_size / DROP_SHARE)},
        .strength = shot.explosion_size};
}

// A worm's speed, in 65536ths of a pixel a frame.
struct Speed {
    std::int64_t x = 0;
    std::int64_t y = 0;
};

constexpr std::int64_t PIXEL = 0x10000;

// The speed a blast that costs a worm `hurt` health gives it, away from the
// blast's middle: a pixel a frame for every five points.
Speed thrown_by(const Blast& blast, Place at, std::int32_t hurt) {
    constexpr std::int64_t POINTS_PER_PIXEL = 5;
    const std::int64_t away = std::max(distance(blast.at, at), 1);
    const std::int64_t pushed = hurt * PIXEL / POINTS_PER_PIXEL;
    return {.x = pushed * (at.x - blast.at.x) / away, .y = pushed * (at.y - blast.at.y) / away};
}

// Whether a worm thrown from `from` at `speed` comes down in the water, as the
// eye follows its way through the air: false once it meets land, whatever it
// slides or bounces to from there.
bool drowns(const sim::MatchState& state, Place from, Speed speed) {
    constexpr std::int32_t MOST_FRAMES = 500;
    constexpr std::int64_t HUNDREDTHS = 100;
    const std::int64_t gravity = std::int64_t{state.settings.gravity} * state.data.frame.gravity_percent / HUNDREDTHS;
    std::int64_t x = from.x * PIXEL;
    std::int64_t y = from.y * PIXEL;
    for (std::int32_t frame = 0; frame < MOST_FRAMES; ++frame) {
        speed.y += gravity;
        x += speed.x;
        y += speed.y;
        const Place at{.x = static_cast<std::int32_t>(x / PIXEL), .y = static_cast<std::int32_t>(y / PIXEL)};
        if (at.y >= state.data.frame.water_level) {
            return true;
        }

        if (land_at(state, at)) {
            return false;
        }
    }

    return false;
}

// The health a worm at `at` loses to `blast`: all of it at its middle, none
// from two pixels for each point of its strength on, `speed` times over in a
// fast match.
std::int32_t hurt_by(const Blast& blast, Place at, std::int32_t speed) {
    constexpr std::int32_t PIXELS_PER_POINT = 2;
    constexpr std::int32_t REACH_BASE = 2;
    const std::int32_t reach = PIXELS_PER_POINT * ((speed * blast.strength) + REACH_BASE);
    const std::int32_t away = distance(blast.at, at);
    return away >= reach ? 0 : blast.strength * (reach - away) / reach;
}

}  // namespace

// The Mole Bomb, whose fire key lets its mole dig, and the Skunk, whose lets
// out its gas, are no such walkers.
bool set_off_running(Weapon weapon) {
    switch (weapon) {
    case Weapon::SHEEP:
    case Weapon::SALLY_ARMY:
    case Weapon::CLONED_SHEEP:
    case Weapon::SHEEP_ON_A_ROPE:
    case Weapon::BARBECUED_SHEEP:
    case Weapon::SHEEP_LAUNCHER:
        return true;
    default:
        return false;
    }
}

std::optional<SetOff> set_off_now(const sim::MatchState& state, std::uint32_t team) {
    std::vector<Blast> blasts;
    SetOff now;
    for (const auto& node : state.objects) {
        const auto* const walker = std::get_if<sim::Projectile>(&node.kind);
        if (walker == nullptr || node.removed || walker->block.launch.team != static_cast<std::int32_t>(team)) {
            continue;
        }

        if (const std::optional<Blast> blast = blast_of(*walker)) {
            blasts.push_back(*blast);
            now.roped = now.roped || throws_rope(walker->block.shot);
        }
    }

    if (blasts.empty()) {
        return std::nullopt;
    }

    const auto speed = static_cast<std::int32_t>(state.data.frame.movement_speed);
    for (std::uint32_t other = 1; other <= state.data.teams.team_count; ++other) {
        const bool own = same_side(state, other, team);
        for (std::uint32_t slot = 1; slot <= MOST_WORMS; ++slot) {
            const sim::Worm* const worm = worm_of(state, other, slot);
            const std::int32_t health = health_of(state, other, slot);
            if (worm == nullptr || health <= 0) {
                continue;
            }

            const Place at = place_of(*worm);
            std::int32_t hurt = 0;
            Speed thrown;
            for (const Blast& blast : blasts) {
                const std::int32_t by_this = hurt_by(blast, at, speed);
                const Speed push = thrown_by(blast, at, by_this);
                hurt += by_this;
                thrown.x += push.x;
                thrown.y += push.y;
            }

            const bool killed = hurt >= health || (hurt > 0 && drowns(state, at, thrown));
            const std::int64_t lost = killed ? health : hurt;
            now.value += own ? -((OWN_POINT * lost) + (killed ? OWN_KILLED : 0))
                             : (ENEMY_POINT * lost) + (killed ? ENEMY_KILLED : 0);
        }
    }

    return now;
}

}  // namespace wh::bot
