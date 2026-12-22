// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/ricochet.hh>

#include <weapons/gunfire.hh>
#include <weapons/melee.hh>
#include <weapons/shown.hh>
#include <world/line.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/match_state.hh>

#include <cstddef>
#include <optional>

namespace wh::sim {

namespace {

using math::Fixed;

// The lists a bullet hits, as the Uzi's are.
constexpr std::uint32_t HIT_LAYERS = 0x21C7CU;
constexpr std::int32_t HIT_REACH = 16;
// How far round where it met the land the slope there is felt for.
constexpr std::int32_t SLOPE_REACH = 4;

struct Way {
    std::int32_t dx = 0;
    std::int32_t dy = 0;
};

// The way out of the land at a pixel, by what is free round it: longer the
// more of it lies to one side.
Way out_of_land(const MatchState& match, std::int32_t x, std::int32_t y) {
    Way out{};
    for (std::int32_t across = -SLOPE_REACH; across <= SLOPE_REACH; ++across) {
        for (std::int32_t down = -SLOPE_REACH; down <= SLOPE_REACH; ++down) {
            if (!landscape_solid(match, x + across, y + down)) {
                out.dx += across;
                out.dy += down;
            }
        }
    }

    return out;
}

// A bullet's way mirrored where it met the land; straight back where the land
// has no side to it, or the way already leads out of it.
Way mirrored(const Way& way, const Way& out) {
    const std::int64_t into = (std::int64_t{way.dx} * out.dx) + (std::int64_t{way.dy} * out.dy);
    if (into >= 0) {
        return {.dx = math::wrapping_neg(way.dx), .dy = math::wrapping_neg(way.dy)};
    }

    const std::int64_t square = (std::int64_t{out.dx} * out.dx) + (std::int64_t{out.dy} * out.dy);
    return {.dx = static_cast<std::int32_t>(way.dx - (2 * into * out.dx / square)),
            .dy = static_cast<std::int32_t>(way.dy - (2 * into * out.dy / square))};
}

std::int32_t along(std::int32_t from, std::int32_t speed, std::int32_t steps) {
    return math::wrapping_add(from, math::wrapping_mul(speed, steps));
}

}  // namespace

void fire_ricochet(MatchDelivery& delivery, const GunSettings& gun, const LaunchParams& shot) {
    MatchState& match = delivery.context();
    const std::uint32_t layers = gun.layers & ~BULLETS_BOUNCE;
    std::int32_t x = shot.x.raw();
    std::int32_t y = shot.y.raw();
    Way way{.dx = shot.speed_x.raw(), .dy = shot.speed_y.raw()};
    std::int32_t left = gun.range;

    // Land that stops it is nearer than its range, so it always has some left.
    for (std::int32_t bounce = 0; bounce <= LUZI_BOUNCES; ++bounce) {
        const std::int32_t ground = cast_ray(match, x, y, way.dx, way.dy, left);
        const std::int32_t struck =
            ray_to_entity(match, delivery.self(), x >> 16, y >> 16, way.dx, way.dy, ground < 0 ? left : ground, layers);
        const bool hit = struck >= 0;
        // It stops a step short of the land, to bounce from there.
        const std::int32_t steps = hit ? struck : ground < 0 ? left : ground > 0 ? ground - 1 : 0;
        const Fixed to_x = Fixed::from_raw(along(x, way.dx, steps));
        const Fixed to_y = Fixed::from_raw(along(y, way.dy, steps));
        show_for_a_moment(delivery, ids::BtSprite::LUZI_BOLT, {.x = Fixed::from_raw(x), .y = Fixed::from_raw(y)},
                          {.x = to_x, .y = to_y});
        if (hit) {
            strike(delivery, Strike{.x = to_x,
                                    .y = to_y,
                                    .reach_x = Fixed::from_int(HIT_REACH).raw(),
                                    .reach_y = Fixed::from_int(HIT_REACH).raw(),
                                    .damage = gun.damage,
                                    .dx = 0,
                                    .dy = 0,
                                    .kind = PushKind::GUNFIRE,
                                    .layers = HIT_LAYERS,
                                    .at_rest_only = false,
                                    .hit_sound = std::nullopt});
            return;
        }

        if (ground < 0) {
            return;
        }

        const Way out = out_of_land(match, along(x, way.dx, ground) >> 16, along(y, way.dy, ground) >> 16);
        way = mirrored(way, out);
        x = to_x.raw();
        y = to_y.raw();
        left -= steps + 1;
    }
}

}  // namespace wh::sim
