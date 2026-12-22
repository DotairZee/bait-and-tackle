// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/dice_bomb.hh>

#include <match/draws.hh>
#include <weapons/projectile_sound.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>

#include <utility>

namespace wh::sim {

void turn_up_face(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    const auto roll = static_cast<std::int32_t>(draw_match_random(delivery.context()) & 0xFFFFU);
    block.surfaced = (roll % DICE_FACES) + 1;
    block.shot.flight = Flight::DICE_LYING;
    block.shot.sprite = std::to_underlying(ids::BtSprite::DICE_FACE);
    block.shot.explosion_size = DICE_BLAST_A_SPOT * block.surfaced;
    block.fuse_left_ms = DICE_SHOWS_MS;
    queue_bt_sound(delivery, projectile.entity.block, ids::BtSound::DICE_ROLL);
}

}  // namespace wh::sim
