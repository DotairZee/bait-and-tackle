// SPDX-License-Identifier: GPL-3.0-or-later
// What the bot reads of a match as it stands.
#include <wh/bot/match_facts.hh>

#include <wh/controls/commands/weapon_keys.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/arrow.hh>
#include <wh/sim/state/crate.hh>
#include <wh/sim/state/entity_base.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/mine.hh>
#include <wh/sim/state/projectile.hh>
#include <wh/sim/state/team.hh>
#include <wh/sim/state/timed_charge.hh>
#include <wh/sim/state/weapon_def.hh>
#include <wh/sim/state/weapon_stock.hh>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace wh::bot {

[[nodiscard]] bool replay_due(const wh::sim::MatchState& state) {
    return state.transient.sync.replay_requested != 0 || state.transient.sync.replaying != 0;
}

[[nodiscard]] Turn turn_of(const wh::sim::MatchState& state) {
    const auto& turn = state.objects.get<wh::sim::Manager>(state.objects.root()).turn;
    return {.team = turn.team, .worm = turn.worm};
}

std::uint32_t playing_team(const wh::sim::MatchState& state) { return replay_due(state) ? 0 : turn_of(state).team; }

// The manager has seen the round over: its end begins.
[[nodiscard]] bool round_over(const wh::sim::MatchState& state) {
    return state.objects.get<wh::sim::Manager>(state.objects.root()).turn.round_over != 0;
}

[[nodiscard]] const wh::sim::Worm* worm_of(const wh::sim::MatchState& state, std::uint32_t team, std::uint32_t slot) {
    for (const auto& node : state.objects) {
        if (const auto* worm = std::get_if<wh::sim::Worm>(&node.kind);
            worm != nullptr && !node.removed && worm->block.team == team && worm->block.slot == slot) {
            return worm;
        }
    }

    return nullptr;
}

std::size_t side_of(const sim::MatchState& state, std::uint32_t team) {
    return static_cast<std::size_t>(state.settings.roster.at(team - 1).alliance);
}

bool same_side(const sim::MatchState& state, std::uint32_t one, std::uint32_t other) {
    return one != 0 && other != 0 && side_of(state, one) == side_of(state, other);
}

std::vector<std::size_t> sides_of(const sim::MatchState& state) {
    std::vector<std::size_t> sides;
    for (std::uint32_t team = 1; team <= state.data.teams.team_count; ++team) {
        sides.push_back(side_of(state, team));
    }

    return sides;
}

[[nodiscard]] std::int32_t health_of(const wh::sim::MatchState& state, std::uint32_t team, std::uint32_t slot) {
    return state.data.teams.teams[team - 1].worms[slot - 1].health;
}

[[nodiscard]] WormState state_of(const wh::sim::MatchState& state, std::uint32_t team, std::uint32_t slot) {
    return state.data.teams.teams[team - 1].worms[slot - 1].control_state;
}

// The weapon in the hand of `team`.
[[nodiscard]] Weapon weapon_of(const wh::sim::MatchState& state, std::uint32_t team) {
    for (const auto& node : state.objects) {
        if (const auto* found = std::get_if<wh::sim::Team>(&node.kind);
            found != nullptr && !node.removed && static_cast<std::uint32_t>(found->block.team) == team) {
            return found->block.weapon;
        }
    }

    return Weapon::NONE;
}

Place place_of(const sim::Worm& worm) { return {.x = worm.entity.block.x.whole(), .y = worm.entity.block.y.whole()}; }

// The living worms of the teams on another side than `team`.
[[nodiscard]] std::vector<Place> enemies(const wh::sim::MatchState& state, std::uint32_t team) {
    std::vector<Place> places;
    for (const auto& node : state.objects) {
        if (const auto* worm = std::get_if<wh::sim::Worm>(&node.kind);
            worm != nullptr && !node.removed && !same_side(state, worm->block.team, team) &&
            health_of(state, worm->block.team, worm->block.slot) > 0) {
            places.push_back({.x = worm->entity.block.x.whole(), .y = worm->entity.block.y.whole()});
        }
    }

    return places;
}

[[nodiscard]] std::int32_t distance(Place one, Place other) {
    const double dx = one.x - other.x;
    const double dy = one.y - other.y;
    return static_cast<std::int32_t>(std::sqrt((dx * dx) + (dy * dy)));
}

// How far `place` is from the nearest of `others`; far for none.
[[nodiscard]] std::int32_t nearest(Place place, std::span<const Place> others) {
    std::int32_t best = 100'000;
    for (const Place other : others) {
        best = std::min(best, distance(place, other));
    }

    return best;
}

[[nodiscard]] std::int32_t nearest_shot(const wh::sim::MatchState& state, std::span<const Place> targets) {
    std::int32_t best = nearest({}, {});
    for (const auto& node : state.objects) {
        if (node.removed) {
            continue;
        }

        const wh::sim::EntityBase* entity = nullptr;
        if (const auto* shot = std::get_if<wh::sim::Projectile>(&node.kind)) {
            entity = &shot->entity;
        } else if (const auto* arrow = std::get_if<wh::sim::Arrow>(&node.kind)) {
            entity = &arrow->entity;
        } else if (const auto* charge = std::get_if<wh::sim::TimedCharge>(&node.kind)) {
            entity = &charge->entity;
        }

        if (entity != nullptr) {
            best = std::min(best, nearest({.x = entity->block.x.whole(), .y = entity->block.y.whole()}, targets));
        }
    }

    return best;
}

// The crates on the map, or those holding `holding`.
[[nodiscard]] std::vector<Place> crates(const wh::sim::MatchState& state, Weapon holding) {
    std::vector<Place> places;
    for (const auto& node : state.objects) {
        if (const auto* crate = std::get_if<wh::sim::Crate>(&node.kind);
            crate != nullptr && !node.removed && (holding == Weapon::NONE || crate->block.contents.weapon == holding)) {
            places.push_back({.x = crate->entity.block.x.whole(), .y = crate->entity.block.y.whole()});
        }
    }

    return places;
}

[[nodiscard]] std::vector<CrateId> crate_ids(const wh::sim::MatchState& state) {
    std::vector<CrateId> ids;
    for (const auto& node : state.objects) {
        if (const auto* crate = std::get_if<wh::sim::Crate>(&node.kind); crate != nullptr && !node.removed) {
            ids.push_back({.handle = crate->block.handle_slot,
                           .drop_x = crate->block.contents.drop_x.whole(),
                           .weapon = crate->block.contents.weapon});
        }
    }

    return ids;
}

// The count of `weapon` the alliances have, the infinite ones left out.
[[nodiscard]] std::int32_t ammo_of(const wh::sim::MatchState& state, Weapon weapon) {
    std::int32_t total = 0;
    for (std::size_t alliance = 0; alliance < state.data.teams.inventories.size(); ++alliance) {
        total += std::max(wh::sim::stock_count(state, alliance, weapon), 0);
    }

    return total;
}

[[nodiscard]] std::int32_t crates_taken(const wh::sim::MatchState& state) {
    std::int32_t taken = 0;
    for (std::uint32_t team = 1; team <= state.data.teams.team_count; ++team) {
        for (const wh::sim::WormRecord& worm : state.data.teams.teams[team - 1].worms) {
            taken += worm.pickups_kind_1 + worm.pickups_kind_5;
        }
    }

    return taken;
}

[[nodiscard]] std::vector<std::int32_t> healths(const wh::sim::MatchState& state) {
    std::vector<std::int32_t> all;
    for (std::uint32_t team = 1; team <= state.data.teams.team_count; ++team) {
        std::int32_t total = 0;
        for (std::uint32_t slot = 1; slot <= MOST_WORMS; ++slot) {
            total += std::max(health_of(state, team, slot), 0);
        }

        all.push_back(total);
    }

    return all;
}

std::vector<std::int32_t> worm_healths(const sim::MatchState& state) {
    std::vector<std::int32_t> all;
    for (std::uint32_t team = 1; team <= state.data.teams.team_count; ++team) {
        for (std::uint32_t slot = 1; slot <= MOST_WORMS; ++slot) {
            all.push_back(std::max(health_of(state, team, slot), 0));
        }
    }

    return all;
}

std::vector<std::int32_t> alive_worms(const sim::MatchState& state) {
    std::vector<std::int32_t> all;
    for (std::uint32_t team = 1; team <= state.data.teams.team_count; ++team) {
        std::int32_t living = 0;
        for (std::uint32_t slot = 1; slot <= MOST_WORMS; ++slot) {
            living += health_of(state, team, slot) > 0 ? 1 : 0;
        }

        all.push_back(living);
    }

    return all;
}

[[nodiscard]] std::vector<Place> mines(const wh::sim::MatchState& state) {
    std::vector<Place> places;
    for (const auto& node : state.objects) {
        if (const auto* mine = std::get_if<wh::sim::Mine>(&node.kind); mine != nullptr && !node.removed) {
            places.push_back({.x = mine->entity.block.x.whole(), .y = mine->entity.block.y.whole()});
        }
    }

    return places;
}

std::int32_t hotkey_group(const wh::sim::MatchState& state, Weapon weapon) {
    return wh::sim::weapon_def(state.setup, weapon).hotkey_group;
}

bool can_choose(const wh::sim::MatchState& state, std::uint32_t team, Weapon weapon) {
    const std::int32_t group = hotkey_group(state, weapon);
    if (!grouped(weapon, group)) {
        return ammo_of(state, weapon) != 0;
    }

    Weapon held = Weapon::NONE;
    for (std::int32_t press = 0; press < 12; ++press) {
        held = wh::controls::group_key_pick(state, static_cast<std::int32_t>(team), group, held);
        if (held == weapon) {
            return true;
        }
    }

    return false;
}

}  // namespace wh::bot
