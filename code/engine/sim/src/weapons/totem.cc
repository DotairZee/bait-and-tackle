// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/totem.hh>

#include <match/countdowns.hh>
#include <teams/team_records.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>
#include <worms/worm.hh>
#include <worms/worm_actions.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/sim/state/bt_match.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <type_traits>
#include <variant>
#include <vector>

namespace wh::sim {

namespace {

using ObjectNode = ObjectTree<Kind>::Node;

const Projectile* standing_totem(const ObjectNode& node) {
    const auto* const other = std::get_if<Projectile>(&node.kind);
    return other != nullptr && !node.removed && other->block.shot.flight == Flight::TOTEM_STANDING ? other : nullptr;
}

// The totem the match built first does the work of all of them.
bool leads(const Projectile& projectile, const MatchState& match) {
    const auto first =
        std::ranges::find_if(match.objects, [](const auto& node) { return standing_totem(node) != nullptr; });
    return &std::get<Projectile>(first->kind) == &projectile;
}

// Each alliance's totems.
std::array<std::int32_t, BT_ALLIANCES> count_totems(const MatchState& match) {
    std::array<std::int32_t, BT_ALLIANCES> totems{};
    for (const auto& node : match.objects) {
        if (const Projectile* const totem = standing_totem(node)) {
            ++totems.at(
                static_cast<std::size_t>(alliance_of(match, static_cast<std::uint32_t>(totem->block.dig_time))));
        }
    }

    return totems;
}

// A worm with health left gains or loses the totems' share, by whether its
// side has more of them than the rest have together.
void share_out(Worm& worm, const std::array<std::int32_t, BT_ALLIANCES>& totems, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const std::int32_t own = totems.at(static_cast<std::size_t>(alliance_of(match, worm.block.team)));
    const std::int32_t others = std::ranges::fold_left(totems, 0, std::plus{}) - own;
    WormRecord& record = record_of(match, worm);
    if (record.health <= 0 || own == others) {
        return;
    }

    if (own > others) {
        record.health = std::max(record.health, std::min(record.health + TOTEM_HEALTH, TOTEM_MOST_HEALTH));
    } else if (const std::int32_t lost = std::min(TOTEM_HEALTH, record.health - 1); lost > 0) {
        spend_health(worm, lost, false, 1, delivery);
    }
}

}  // namespace

void raise_totem(Projectile& projectile, MatchDelivery& delivery) {
    projectile.block.heading = coming_turn(delivery.context());
    stay_as(projectile, Flight::TOTEM_STANDING, delivery);
    queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::TOTEM_CHANT);
}

bool totem_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    if (projectile.entity.block.drowned != 0) {
        return false;
    }

    stand_on_land(match, projectile);
    const std::int32_t turn = coming_turn(match);
    if (projectile.block.heading == turn) {
        return true;
    }

    projectile.block.heading = turn;
    if (!leads(projectile, match)) {
        return true;
    }

    const auto totems = count_totems(match);
    std::vector<ObjectId> worms;
    for (const auto& node : match.objects) {
        if (!node.removed && std::holds_alternative<Worm>(node.kind)) {
            worms.push_back(node.id);
        }
    }

    keep_physics_running(match);
    queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::TOTEM_CHANT);
    for (const ObjectId id : worms) {
        delivery.call(id, [&totems](auto& object, MatchDelivery& own) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
                share_out(object, totems, own);
            }
        });
    }

    return true;
}

}  // namespace wh::sim
