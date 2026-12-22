// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/flare.hh>

#include <match/draws.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>
#include <weapons/worms_at_hand.hh>
#include <world/line.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/wrapping.hh>

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace wh::sim {

namespace {

using math::Fixed;

// Half a crate's width and more, which it keeps from the map's sides.
constexpr std::int32_t SIDE_MARGIN = 16;
// Above an open map a crate starts as high as WA's do.
constexpr std::int32_t OPEN_SKY = -256;
// Under a roof it starts this far below it.
constexpr std::int32_t BELOW_ROOF = 12;

}  // namespace

void light_flare(Projectile& projectile, MatchDelivery& delivery) {
    projectile.block.heading = coming_turn(delivery.context());
    projectile.block.shot.sprite = std::to_underlying(ids::BtSprite::FLARE);
    stay_as(projectile, Flight::FLARE_BURNING, delivery);
    queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::FLARE_BURN);
}

bool flare_frame(Projectile& projectile, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    if (projectile.entity.block.drowned != 0) {
        return false;
    }

    stand_on_land(match, projectile);
    return math::wrapping_sub(coming_turn(match), projectile.block.heading) <= FLARE_TURNS;
}

ComesIn comes_in_at(const MatchState& match, std::int32_t x, std::int32_t y) {
    const std::int32_t column =
        std::clamp(x, SIDE_MARGIN, std::max(SIDE_MARGIN, math::wrapping_sub(match.setup.map_width, SIDE_MARGIN)));
    if (!match.setup.has_border) {
        return {.x = Fixed::from_int(column), .y = Fixed::from_int(OPEN_SKY)};
    }

    // Out of the land there first, then up to the roof.
    std::int32_t row = std::max(y, 1);
    while (row > 1 && landscape_solid(match, column, row)) {
        --row;
    }

    while (row > 1 && !landscape_solid(match, column, row - 1)) {
        --row;
    }

    return {.x = Fixed::from_int(column), .y = Fixed::from_int(std::min(row + BELOW_ROOF, std::max(y, 1)))};
}

std::optional<ComesIn> drop_by_flare(MatchState& match) {
    const std::vector<const Projectile*> flares = shots_that(match, Flight::FLARE_BURNING);
    if (flares.empty()) {
        return std::nullopt;
    }

    const EntityBlock& flare = flares.at((draw_match_random(match) & 0xFFFFU) % flares.size())->entity.block;
    const auto roll = static_cast<std::int32_t>(draw_match_random(match) & 0xFFFFU);
    const std::int32_t aside = (roll % ((2 * FLARE_REACH) + 1)) - FLARE_REACH;
    return comes_in_at(match, math::wrapping_add(flare.x.whole(), aside), flare.y.whole());
}

}  // namespace wh::sim
