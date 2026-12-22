// SPDX-License-Identifier: GPL-3.0-or-later
#include <worms/emergency_teleport.hh>

#include <objects/drop_point.hh>
#include <weapons/worms_at_hand.hh>
#include <worms/worm.hh>
#include <worms/worm_teleport.hh>

#include <wh/math/fixed.hh>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <type_traits>
#include <vector>

namespace wh::sim {

namespace {

// Two worms arrive at least this many pixels apart, across or down, if a few
// draws find such a place.
constexpr std::int32_t APART = 32;
constexpr std::int32_t DRAWS = 8;

bool taken(const std::vector<DropPoint>& places, const DropPoint& point) {
    return std::ranges::any_of(places, [&](const DropPoint& place) {
        return std::max(std::abs(place.x.whole() - point.x.whole()), std::abs(place.y.whole() - point.y.whole())) <
               APART;
    });
}

std::optional<DropPoint> place_apart(MatchState& match, const std::vector<DropPoint>& places) {
    std::optional<DropPoint> point;
    for (std::int32_t draw = 0; draw < DRAWS; ++draw) {
        point = pick_worm_respawn_position(match, DropRandom::MATCH);
        if (!point || !taken(places, *point)) {
            break;
        }
    }

    return point;
}

}  // namespace

void teleport_team(Worm& worm, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    std::vector<ObjectId> team;
    for (const ObjectId id : worms_in_play(match)) {
        if (match.objects.get<Worm>(id).block.team == worm.block.team) {
            team.push_back(id);
        }
    }

    std::vector<DropPoint> places;
    for (const ObjectId id : team) {
        const std::optional<DropPoint> point = place_apart(match, places);
        if (!point) {
            return;
        }

        places.push_back(*point);
        delivery.call(id, [&point](auto& object, MatchDelivery& own) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
                object.block.target_x = point->x.raw();
                object.block.target_y = point->y.raw();
                teleport(object, own);
            }
        });
    }
}

}  // namespace wh::sim
