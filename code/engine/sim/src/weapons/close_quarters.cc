// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/close_quarters.hh>

#include <effects/effects.hh>
#include <match/draws.hh>
#include <match/registry.hh>
#include <match/send.hh>
#include <objects/crate.hh>
#include <objects/gas_cloud.hh>
#include <teams/team_records.hh>
#include <weapons/melee.hh>
#include <weapons/pointed.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/shown.hh>
#include <weapons/worms_at_hand.hh>
#include <world/entities.hh>
#include <world/entity_sound.hh>
#include <worms/worm.hh>
#include <worms/worm_actions.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/angle.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/push.hh>
#include <wh/sim/state/crate.hh>
#include <wh/sim/state/gravestone.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <type_traits>
#include <variant>

namespace wh::sim {

namespace {

using math::Fixed;

// A worm as high or low as this from the striker is still in front of it.
constexpr std::int32_t LEVEL = 20;
// The Equaliser pushes the other worm away at two pixels a frame, and one up.
constexpr std::int32_t EQUALISER_PUSH = 0x20000;
constexpr std::int32_t EQUALISER_LIFT = -0x10000;
// The sneeze blows at three pixels a frame, and one and a half up.
constexpr std::int32_t SNEEZE_PUSH = 0x30000;
constexpr std::int32_t SNEEZE_LIFT = -0x18000;
// A cloud of it starts at up to four pixels a frame.
constexpr std::int32_t SNEEZE_CLOUD_SPEED = 4;
// The Cracker Jack strikes 14 pixels ahead, as far each way, and throws at ten
// pixels a frame.
constexpr std::int32_t CRACKER_AHEAD = 14;
constexpr std::int32_t CRACKER_REACH = 0x120000;
constexpr std::int32_t CRACKER_STRENGTH = 10;
constexpr std::uint32_t QUARTER_TURN = 0x4000;
// What it strikes: worms wherever they are, mines, crates and oil drums.
constexpr std::uint32_t CRACKER_LAYERS = 0x20CFC;
// The dug-up crate jumps out of the ground this far ahead, where the digger
// does not take it at once, and this fast in pixels a frame.
constexpr std::int32_t CRATE_AHEAD = 36;
constexpr std::int32_t CRATE_UP = 8;
constexpr std::int32_t CRATE_JUMP = 5;
constexpr std::int32_t CRATE_THROW = 1;
// What lies in a grave: Clan Wars' nine great weapons, each as likely.
constexpr std::array GRAVE_GOODS{
    Weapon::BANANA_BOMB, Weapon::HOLY_GRENADE, Weapon::SUPER_SHEEP, Weapon::ARMAGEDDON,   Weapon::BUFFALO_OF_LIES,
    Weapon::DONKEY,      Weapon::OLD_WOMAN,    Weapon::BOGGY_B,     Weapon::BOVINE_BLITZ,
};

// The Knock-Out's swing is heard as WA's Baseball Bat's is.
constexpr std::int32_t SWING_PRIORITY = 3;

Worm& worm_of(MatchState& match, ObjectId id) { return match.objects.get<Worm>(id); }

// How far ahead of the striker the thing is, the way the striker faces.
std::int32_t ahead_of(const Worm& striker, const EntityBlock& thing) {
    return math::wrapping_mul(striker.block.facing,
                              math::wrapping_sub(thing.x.whole(), striker.entity.block.x.whole()));
}

// The nearest other worm in front of the striker, within `reach`.
ObjectId worm_in_front(const MatchState& match, ObjectId self, std::int32_t reach) {
    const Worm& striker = match.objects.get<Worm>(self);
    ObjectId found = NO_OBJECT;
    std::int32_t best = reach + 1;
    for (const ObjectId id : worms_in_play(match)) {
        const EntityBlock& other = match.objects.get<Worm>(id).entity.block;
        const std::int32_t ahead = ahead_of(striker, other);
        const std::int32_t off = std::abs(math::wrapping_sub(other.y.whole(), striker.entity.block.y.whole()));
        if (id != self && ahead >= 0 && ahead < best && off <= LEVEL) {
            found = id;
            best = ahead;
        }
    }

    return found;
}

void knock_out(MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    // The swing is heard whether or not it lands.
    queue_sound_at(delivery, worm_of(match, delivery.self()).entity.block, ids::EffectSample::BASEBALL_BAT_RELEASE,
                   SWING_PRIORITY);
    const ObjectId id = worm_in_front(match, delivery.self(), KNOCK_OUT_REACH);
    if (id == NO_OBJECT || shielded(match, worm_of(match, id).block)) {
        return;
    }

    const WormBlock& victim = worm_of(match, id).block;
    match.bt.asleep.at(victim.team - 1).at(victim.slot - 1) = 1;
    const EntityBlock& struck = worm_of(match, id).entity.block;
    show_for_a_moment(delivery, ids::BtSprite::PUNCH_STAR, {.x = struck.x, .y = struck.y},
                      {.x = struck.x, .y = struck.y}, {.frames = STAR_FRAMES});
    queue_bt_sound(delivery, struck, ids::BtSound::KNOCK_OUT);
}

void push_off(MatchDelivery& delivery, ObjectId id, std::int32_t across, std::int32_t down) {
    const Worm& striker = worm_of(delivery.context(), delivery.self());
    send_to(delivery, id,
            Push{.kind = PushKind::PROD,
                 .x = striker.entity.block.x,
                 .y = striker.entity.block.y,
                 .dx = math::wrapping_mul(striker.block.facing, across),
                 .dy = down,
                 .damage = 0,
                 .team = static_cast<std::int32_t>(striker.block.team)});
}

// Half of what the one has over the other goes across, the odd point lost.
void share_health(MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const ObjectId self = delivery.self();
    const ObjectId id = worm_in_front(match, self, EQUALISER_REACH);
    if (id == NO_OBJECT || shielded(match, worm_of(match, id).block)) {
        queue_bt_sound(delivery, worm_of(match, self).entity.block, ids::BtSound::FIZZLE);
        return;
    }

    const EntityBlock& own = worm_of(match, self).entity.block;
    const EntityBlock& other = worm_of(match, id).entity.block;
    show_for_a_moment(delivery, ids::BtSprite::EQUALISER_BEAM, {.x = own.x, .y = own.y}, {.x = other.x, .y = other.y});
    queue_bt_sound(delivery, own, ids::BtSound::EQUALISE);

    const std::int32_t more = record_of(match, worm_of(match, self)).health;
    const std::int32_t less = record_of(match, worm_of(match, id)).health;
    const std::int32_t share = std::abs(math::wrapping_sub(more, less)) / 2;
    const ObjectId loser = more > less ? self : id;
    const ObjectId winner = more > less ? id : self;
    if (share != 0) {
        std::int32_t& gaining = record_of(match, worm_of(match, winner)).health;
        gaining = math::wrapping_add(gaining, share);
        delivery.call(loser, [share](auto& object, MatchDelivery& its) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Worm>) {
                spend_health(object, share, false, 1, its);
            }
        });
    }

    push_off(delivery, id, EQUALISER_PUSH, EQUALISER_LIFT);
}

ObjectId grave_at(const MatchState& match, ObjectId worm) {
    const EntityBlock& at = match.objects.get<Worm>(worm).entity.block;
    for (const auto& node : match.objects) {
        const auto* const grave = std::get_if<Gravestone>(&node.kind);
        if (grave != nullptr && !node.removed &&
            std::abs(math::wrapping_sub(grave->entity.block.x.whole(), at.x.whole())) <= GRAVE_REACH &&
            std::abs(math::wrapping_sub(grave->entity.block.y.whole(), at.y.whole())) <= GRAVE_REACH) {
            return node.id;
        }
    }

    return NO_OBJECT;
}

void dig_grave(MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    if (grave_at(match, delivery.self()) == NO_OBJECT) {
        return;
    }

    const Worm& digger = worm_of(match, delivery.self());
    queue_bt_sound(delivery, digger.entity.block, ids::BtSound::DIG_GRAVE);
    CrateContents contents{};
    contents.kind = CrateKind::WEAPON;
    contents.weapon = GRAVE_GOODS.at((draw_match_random(match) & 0xFFFFU) % GRAVE_GOODS.size());
    contents.amount = 1;
    contents.drop_x = digger.entity.block.x + Fixed::from_int(math::wrapping_mul(digger.block.facing, CRATE_AHEAD));
    contents.drop_y = digger.entity.block.y - Fixed::from_int(CRATE_UP);
    const Fixed ground = digger.entity.block.y;
    show_for_a_moment(delivery, ids::BtSprite::DIRT, {.x = contents.drop_x, .y = ground},
                      {.x = contents.drop_x, .y = ground}, {.frames = DIRT_FRAMES});
    const std::int32_t facing = digger.block.facing;
    const ObjectId crate = spawn_crate(delivery, contents, CrateEntry::DROPPED);
    if (crate != NO_OBJECT) {
        EntityBlock& entity = match.objects.get<Crate>(crate).entity.block;
        entity.speed_x = Fixed::from_int(math::wrapping_mul(facing, CRATE_THROW));
        entity.speed_y = -Fixed::from_int(CRATE_JUMP);
    }
}

void sneeze(MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const ObjectId self = delivery.self();
    const EntityBlock at = worm_of(match, self).entity.block;
    const std::int32_t facing = worm_of(match, self).block.facing;
    const auto team = static_cast<std::int32_t>(worm_of(match, self).block.team);
    queue_bt_sound(delivery, at, ids::BtSound::VIRUS_BUBBLE);
    for (const ObjectId id : worms_in_play(match)) {
        const EntityBlock& other = worm_of(match, id).entity.block;
        const std::int32_t ahead = ahead_of(worm_of(match, self), other);
        const std::int32_t down = math::wrapping_sub(other.y.whole(), at.y.whole());
        if (id == self || ahead < 0 || ahead > SNEEZE_REACH || down < -SNEEZE_UP || down > SNEEZE_DOWN) {
            continue;
        }

        poison_near(delivery, other.x, other.y, 0, SNEEZE_POISON, team);
        push_off(delivery, id, SNEEZE_PUSH, SNEEZE_LIFT);
    }

    for (std::int32_t cloud = 1; cloud <= SNEEZE_CLOUDS; ++cloud) {
        const std::int32_t speed = Fixed::from_int(SNEEZE_CLOUD_SPEED).raw() * cloud / SNEEZE_CLOUDS;
        release_gas_cloud(delivery, at.x, at.y, Fixed::from_raw(math::wrapping_mul(facing, speed)), {}, SNEEZE_POISON,
                          team);
    }
}

// It throws whatever it hits at any angle from level to straight up.
void snap(MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const Worm& striker = worm_of(match, delivery.self());
    const std::int32_t facing = striker.block.facing;
    const math::Angle angle{static_cast<std::uint16_t>(draw_match_random(match) % QUARTER_TURN)};
    queue_bt_sound(delivery, striker.entity.block, ids::BtSound::CRACKER_SNAP);
    strike(delivery,
           Strike{.x = striker.entity.block.x + Fixed::from_int(math::wrapping_mul(facing, CRACKER_AHEAD)),
                  .y = striker.entity.block.y,
                  .reach_x = CRACKER_REACH,
                  .reach_y = CRACKER_REACH,
                  .damage = CRACKER_DAMAGE,
                  .dx = math::wrapping_mul(facing, math::wrapping_mul(CRACKER_STRENGTH, math::cosine(angle).raw())),
                  .dy = math::wrapping_mul(-CRACKER_STRENGTH, math::sine(angle).raw()),
                  .kind = PushKind::DRAGON_BALL,
                  .layers = CRACKER_LAYERS,
                  .at_rest_only = true});
}

}  // namespace

CloseBlow close_blow(const MatchState& match, const WeaponDef& weapon) {
    if (!match.setup.bt.on || weapon.aim_style != AimStyle::IN_PLACE || in_place_type(weapon) != InPlaceType::PROD) {
        return CloseBlow::NONE;
    }

    return weapon_settings<ProdSettings>(weapon).blow;
}

void strike_close(MatchDelivery& delivery, CloseBlow blow) {
    switch (blow) {
    case CloseBlow::KNOCK_OUT:
        knock_out(delivery);
        return;
    case CloseBlow::SHARE_HEALTH:
        share_health(delivery);
        return;
    case CloseBlow::DIG_GRAVE:
        dig_grave(delivery);
        return;
    case CloseBlow::SNEEZE:
        sneeze(delivery);
        return;
    default:
        snap(delivery);
        return;
    }
}

bool digs_at_nothing(const MatchState& match, const WeaponDef& weapon, ObjectId worm) {
    return close_blow(match, weapon) == CloseBlow::DIG_GRAVE && grave_at(match, worm) == NO_OBJECT;
}

bool sleeps_through(MatchState& match, std::uint32_t team, std::int32_t slot, bool wakes) {
    if (!match.setup.bt.on || slot < 1 || slot > static_cast<std::int32_t>(BT_WORMS)) {
        return false;
    }

    auto& sleepers = match.bt.asleep.at(team - 1);
    std::uint8_t& asleep = sleepers.at(static_cast<std::size_t>(slot - 1));
    if (asleep == 0) {
        return false;
    }

    const TeamRecord& record = team_record(match, team);
    bool another = false;
    for (std::size_t index = 0; index < BT_WORMS; ++index) {
        another = another || (record.worms.at(index).health > 0 && sleepers.at(index) == 0);
    }

    if (wakes) {
        asleep = 0;
    }

    return another;
}

}  // namespace wh::sim
