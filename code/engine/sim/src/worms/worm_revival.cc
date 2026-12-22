// SPDX-License-Identifier: GPL-3.0-or-later
#include <worms/worm_revival.hh>

#include <match/registry.hh>
#include <objects/gravestone.hh>
#include <teams/team_construct.hh>
#include <teams/team_records.hh>
#include <world/collision.hh>
#include <world/entities.hh>
#include <worms/idle_animations.hh>
#include <worms/worm.hh>
#include <worms/worm_construct.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/layer.hh>
#include <wh/sim/state/roster_record.hh>
#include <wh/sim/state/roster_worm.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <variant>

namespace wh::sim {

namespace {

using math::Fixed;

// A worm's shape, which needs more room than its gravestone's: it stands up to
// this many pixels above where the gravestone was.
constexpr std::uint32_t WORM_SHAPE = 3;
constexpr std::int32_t MOST_ROOM = 48;

struct Buried {
    std::uint32_t team = 0;
    std::uint32_t slot = 0;
};

// Whose grave it is, no team for a grave nobody remembers.
Buried buried_under(const MatchState& match, ObjectId gravestone) {
    for (std::uint32_t team = 0; team < match.bt.graves.size(); ++team) {
        const auto& graves = match.bt.graves.at(team);
        const auto found = std::ranges::find(graves, gravestone.value);
        if (found != graves.end()) {
            return {.team = team + 1, .slot = static_cast<std::uint32_t>(found - graves.begin()) + 1};
        }
    }

    return {};
}

bool any_left(const TeamRecord& team) {
    return std::ranges::any_of(team.worms, [](const WormRecord& worm) { return worm.health > 0; });
}

// The lowest place at the gravestone where a worm fits.
WormPlacement standing_room(MatchState& match, ObjectId gravestone) {
    const EntityBlock& at = entity_of(match, gravestone)->block;
    const Fixed x = at.x;
    const Fixed y = at.y;
    std::int32_t up = 0;
    while (up < MOST_ROOM && find_collision(match, gravestone, x, y - Fixed::from_int(up), WORM_SHAPE,
                                            layer_bit(Layer::LANDSCAPE)) != NO_OBJECT) {
        ++up;
    }

    return {.x = x, .y = y - Fixed::from_int(up)};
}

// What the match keeps of the worm's and its team's roster records.
RosterRecord roster_of(MatchState& match, const Buried& who, std::int32_t health) {
    const RosterTeam& settings = match.settings.roster.at(who.team - 1);
    const TeamRecord& team = team_record(match, who.team);
    const WormRecord& record = worm_record(match, who.team, who.slot);
    RosterRecord roster{};
    roster.player = settings.player;
    roster.speech_bank = settings.speech_bank;
    std::ranges::copy(team.name, roster.name.begin());
    RosterWorm& worm = roster.worms.at(who.slot - 1);
    worm.health = static_cast<std::uint16_t>(health);
    std::ranges::copy_n(record.name.begin(), std::ssize(worm.name), worm.name.begin());
    worm.name.back() = 0;
    return roster;
}

}  // namespace

void remember_grave(MatchState& match, const Worm& worm, ObjectId gravestone) {
    if (match.setup.bt.on) {
        match.bt.graves.at(worm.block.team - 1).at(worm.block.slot - 1) = gravestone.value;
    }
}

void revive_worm(MatchDelivery& delivery, ObjectId gravestone, std::int32_t health) {
    MatchState& match = delivery.context();
    const Buried who = buried_under(match, gravestone);
    if (who.team == 0 || !any_left(team_record(match, who.team))) {
        return;
    }

    match.bt.graves.at(who.team - 1).at(who.slot - 1) = 0;
    const WormPlacement placement = standing_room(match, gravestone);
    swallow_gravestone(delivery, gravestone);

    const RosterRecord roster = roster_of(match, who, health);
    worm_record(match, who.team, who.slot).health = health;
    const auto team = static_cast<std::int32_t>(who.team);
    const auto slot = static_cast<std::int32_t>(who.slot);
    const ObjectId team_object = find_team(match.objects, team);
    const ObjectId id = build_worm(match, team_object, roster, roster.worms.at(who.slot - 1), team, slot, placement);
    delivery.call(id, [](auto& object, MatchDelivery& own) {
        if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
            set_state(object, WormState::IDLE, own);
            keep_idle_animation(object, own.context());
        }
    });
    if (match.settings.rules().team_worm_bags()) {
        append_to_worm_bag(match.objects.get<Team>(team_object).block, slot);
    }
}

}  // namespace wh::sim
