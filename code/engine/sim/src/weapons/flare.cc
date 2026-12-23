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
// The columns a crate may come down in are this far apart.
constexpr std::int32_t COLUMN_GAP = 4;

// Whether something falling from there comes down on land, not in the water.
bool lands(const MatchState& match, const ComesIn& from) {
    for (std::int32_t row = std::max(from.y.whole(), 0); row < match.data.frame.water_level; ++row) {
        if (landscape_solid(match, from.x.whole(), row)) {
            return true;
        }
    }

    return false;
}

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

bool flare_burns(const MatchState& match) {
    return match.setup.bt.on && !shots_that(match, Flight::FLARE_BURNING).empty();
}

std::optional<ComesIn> drop_by_flare(MatchState& match) {
    const std::vector<const Projectile*> flares = shots_that(match, Flight::FLARE_BURNING);
    if (flares.empty()) {
        return std::nullopt;
    }

    const EntityBlock& flare = flares.at((draw_match_random(match) & 0xFFFFU) % flares.size())->entity.block;
    std::vector<ComesIn> places;
    for (std::int32_t aside = -FLARE_REACH; aside <= FLARE_REACH; aside += COLUMN_GAP) {
        const ComesIn from = comes_in_at(match, math::wrapping_add(flare.x.whole(), aside), flare.y.whole());
        if (lands(match, from)) {
            places.push_back(from);
        }
    }

    const std::uint32_t drawn = draw_match_random(match) & 0xFFFFU;
    return places.empty() ? comes_in_at(match, flare.x.whole(), flare.y.whole()) : places.at(drawn % places.size());
}

}  // namespace wh::sim
