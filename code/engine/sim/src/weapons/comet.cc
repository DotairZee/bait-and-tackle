// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/comet.hh>

#include <manager/turn.hh>
#include <match/camera.hh>
#include <weapons/projectile_sound.hh>
#include <world/collision.hh>
#include <world/crater.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/angle.hh>
#include <wh/math/distance.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>

#include <array>
#include <cstddef>
#include <utility>

namespace wh::sim {

namespace {

using math::Fixed;

constexpr std::int32_t HELD_PHYSICS_FRAMES = 12;
// It burns three holes of the Mole Bomb's tunnel's size abreast, twice a frame.
constexpr std::size_t BURN_CUT = 1;
constexpr std::array ACROSS{-10, 0, 10};
constexpr std::int32_t BURNS_A_FRAME = 2;

void burn(const EntityBlock& at, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    for (const std::int32_t across : ACROSS) {
        const std::int32_t x = math::wrapping_add(at.x.whole(), across);
        if (cut_meets_landscape(match, BURN_CUT, x, at.y.whole())) {
            cut_landscape(delivery, BURN_CUT, x, at.y.whole());
        }
    }
}

}  // namespace

void call_comet(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    block.dig_x = entity.x;
    block.dig_y = entity.y;
    // It comes the way the beacon was thrown.
    block.direction = block.launch.speed_x.raw() < 0 ? -1 : 1;
    const Fixed start_y = Fixed::from_int(-COMET_ABOVE);
    const Fixed aside = Fixed::from_raw((entity.y - start_y).raw() / 2);
    entity.collides_with = 0;
    entity.settle_hold = 1;
    static_cast<void>(move_to(match, delivery.self(),
                              entity.x - Fixed::from_raw(math::wrapping_mul(block.direction, aside.raw())), start_y));
    block.shot.flight = Flight::COMET;
    block.shot.sprite = std::to_underlying(ids::BtSprite::COMET);
    queue_bt_sound(delivery, entity, ids::BtSound::COMET_ROAR);
}

DrillStep comet_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    Fixed dx = block.dig_x - entity.x;
    Fixed dy = block.dig_y - entity.y;
    const std::int32_t left = math::normalize(dx, dy, match.settings.logic_version).whole();
    hold_physics(match, HELD_PHYSICS_FRAMES);
    set_focus(match, block.dig_x, block.dig_y);
    if (left <= COMET_SPEED) {
        static_cast<void>(move_to(match, delivery.self(), block.dig_x, block.dig_y));
        return DrillStep::EXPLODES;
    }

    constexpr std::int32_t STEP = COMET_SPEED / BURNS_A_FRAME;
    for (std::int32_t burnt = 0; burnt < BURNS_A_FRAME; ++burnt) {
        static_cast<void>(move_to(match, delivery.self(),
                                  entity.x + Fixed::from_raw(math::wrapping_mul(dx.raw(), STEP)),
                                  entity.y + Fixed::from_raw(math::wrapping_mul(dy.raw(), STEP))));
        burn(entity, delivery);
    }

    entity.speed_x = {};
    entity.speed_y = {};
    return DrillStep::GOES_ON;
}

}  // namespace wh::sim
