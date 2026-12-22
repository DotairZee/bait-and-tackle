// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/bt_shot_draw.hh>

#include <wh/ids/bt_sprite_ids.hh>
#include <wh/ids/sprite_ids.hh>
#include <wh/math/angle.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/bt_shot_poses.hh>

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace wh::renderer::match_view {

namespace {

using ids::BtSprite;
using math::Fixed;

constexpr std::uint32_t MIRRORED = 0x40000;
constexpr std::int32_t HALF_TURN = 0x8000;
// How many frames one loop of each takes.
constexpr std::uint32_t WINGS_LOOP = 16;
constexpr std::uint32_t ROTOR_LOOP = 8;
constexpr std::uint32_t COW_LOOP = 12;
constexpr std::uint32_t BOLT_LOOP = 8;
constexpr std::uint32_t CHARM_LOOP = 48;
constexpr std::uint32_t FLARE_LOOP = 16;
constexpr std::uint32_t FLARE_SPIN_LOOP = 32;
constexpr std::uint32_t DRONE_LOOP = 8;
constexpr std::uint32_t ROCKET_LOOP = 8;
constexpr std::uint32_t SUBMARINE_LOOP = 40;
constexpr std::uint32_t COMET_LOOP = 12;
constexpr std::uint32_t DOLL_LOOP = 48;
constexpr std::uint32_t BEAM_LOOP = 8;
// The monkey comes in from one side and leaves by the other, highest at both
// ends.
constexpr std::int32_t MONKEY_ACROSS = 9;
constexpr std::int32_t MONKEY_RISES = 3;
constexpr std::int32_t MONKEY_LIFT = 30;
// Boggy B hangs this far over his target.
constexpr std::int32_t BOGGY_LIFT = 180;
// The gap between the pieces of a tongue, a tail and a beam.
constexpr std::int32_t LINK_GAP = 7;
constexpr std::int32_t BEAM_GAP = 12;
// The submarine shows this much above the water.
constexpr std::int32_t SUBMARINE_LIFT = 6;

struct Look {
    BtSprite sprite = BtSprite::STICKY;
    std::int32_t phase = 0;
    bool mirrored = false;
};

// The phase `frame` is at in a loop of `frames`.
std::int32_t looped(std::uint32_t frame, std::uint32_t frames) {
    return static_cast<std::int32_t>((frame % frames) * static_cast<std::uint32_t>(Fixed::ONE_RAW) / frames);
}

// The phase of a sprite that points up at 0, pointing along a way.
std::int32_t pointing(Fixed dx, Fixed dy) {
    return math::atan2(dx, Fixed::from_raw(math::wrapping_neg(dy.raw()))).units;
}

// The phase of a sprite that is level at 0, where one that points up has
// `phase`.
std::int32_t levelled(std::int32_t phase) { return (phase - (Fixed::ONE_RAW / 4)) & (Fixed::ONE_RAW - 1); }

void put(renderer::DrawList& list, const renderer::SortKey& key, Fixed x, Fixed y, const Look& look) {
    static_cast<void>(
        list.push(renderer::WorldSprite{.key = key,
                                        .x = x,
                                        .y = y,
                                        .sprite = std::to_underlying(look.sprite) | (look.mirrored ? MIRRORED : 0U),
                                        .phase = look.phase}));
}

// The place `part` of `whole` of the way from one coordinate to another.
Fixed between(Fixed from, Fixed to, std::int32_t part, std::int32_t whole) {
    return from + Fixed::from_int(static_cast<std::int32_t>(std::int64_t{(to - from).whole()} * part / whole));
}

// Pieces of `look`, `gap` pixels apart, from one place to the other.
void draw_links(const renderer::SortKey& key, Fixed from_x, Fixed from_y, Fixed to_x, Fixed to_y, std::int32_t gap,
                const Look& look, renderer::DrawList& list) {
    const std::int32_t across = std::abs((to_x - from_x).whole());
    const std::int32_t down = std::abs((to_y - from_y).whole());
    const std::int32_t pieces = std::max(std::max(across, down) / gap, 1);
    for (std::int32_t piece = 0; piece < pieces; ++piece) {
        put(list, key, between(from_x, to_x, piece, pieces), between(from_y, to_y, piece, pieces), look);
    }
}

// The tongue or the tail, as far out as it is.
void draw_lash(const ProjectileScene& shot, const renderer::SortKey& key, renderer::DrawList& list) {
    const Fixed tip_x = between(shot.x, shot.bt.end_x, shot.bt.lashed, sim::LASH_WHOLE);
    const Fixed tip_y = between(shot.y, shot.bt.end_y, shot.bt.lashed, sim::LASH_WHOLE);
    draw_links(key, shot.x, shot.y, tip_x, tip_y, LINK_GAP,
               {.sprite = shot.bt.tail ? BtSprite::STINGER_LINK : BtSprite::TONGUE_LINK}, list);
    put(list, key, tip_x, tip_y,
        {.sprite = shot.bt.tail ? BtSprite::STINGER_TIP : BtSprite::TONGUE_TIP,
         .phase = pointing(shot.bt.end_x - shot.x, shot.bt.end_y - shot.y)});
}

// Boggy B under his rotor, his sight below him, and once he has thrown it, his
// grenade on its way down.
void draw_boggy(const ProjectileScene& shot, const renderer::SortKey& key, renderer::DrawList& list) {
    const Fixed x = shot.target_x + Fixed::from_int(shot.bt.sway);
    const Fixed y = shot.target_y - Fixed::from_int(BOGGY_LIFT);
    put(list, key, x, y, {.sprite = BtSprite::PARATROOPER, .phase = looped(shot.frame, ROTOR_LOOP)});
    if (shot.bt.left == 0) {
        static_cast<void>(list.push(renderer::WorldSprite{
            .key = key, .x = x, .y = shot.target_y, .sprite = std::to_underlying(ids::Sprite::CURSORR), .phase = 0}));
        return;
    }

    // It falls faster and faster: the square of the time it has fallen for.
    const std::int32_t fallen = sim::BOGGY_FALL_FRAMES - shot.bt.left;
    const std::int32_t whole = sim::BOGGY_FALL_FRAMES * sim::BOGGY_FALL_FRAMES;
    static_cast<void>(list.push(renderer::WorldSprite{
        .key = key,
        .x = shot.bt.end_x,
        .y = between(shot.bt.end_y - Fixed::from_int(BOGGY_LIFT), shot.bt.end_y, fallen * fallen, whole),
        .sprite = std::to_underlying(ids::Sprite::GRENADE),
        .phase = looped(shot.frame, FLARE_SPIN_LOOP)}));
}

// The Winged Monkey, over the place it brings its oil drum to at the middle of
// its flight.
void draw_monkey(const ProjectileScene& shot, const renderer::SortKey& key, renderer::DrawList& list) {
    const std::int32_t past = shot.bt.age - sim::MONKEY_ARRIVES_FRAMES;
    put(list, key, shot.target_x + Fixed::from_int(past * MONKEY_ACROSS),
        shot.target_y - Fixed::from_int(MONKEY_LIFT + (std::abs(past) * MONKEY_RISES)),
        {.sprite = BtSprite::WINGED_MONKEY, .phase = looped(shot.frame, WINGS_LOOP)});
}

// What calls the Bovine Blitz's cows down crosses the sky as WA's own strikes'
// plane does.
void draw_plane(const ProjectileScene& shot, const renderer::SortKey& key, renderer::DrawList& list) {
    static_cast<void>(list.push(
        renderer::WorldSprite{.key = key,
                              .x = shot.x,
                              .y = shot.y,
                              .sprite = std::to_underlying(ids::Sprite::AIRJETB) | (shot.direction > 0 ? MIRRORED : 0U),
                              .phase = looped(shot.frame, WINGS_LOOP)}));
}

// The pieces of a line that shows for a moment: the Equaliser's beam, one of
// the Electric Sheep's shocks, or the way of a Luzi's bullet.
std::optional<Look> beam_look(const ProjectileScene& shot) {
    switch (shot.look.sprite) {
    case std::to_underlying(BtSprite::EQUALISER_BEAM):
        return Look{.sprite = BtSprite::EQUALISER_BEAM, .phase = looped(shot.frame, BEAM_LOOP)};
    case std::to_underlying(BtSprite::SPARK):
        return Look{.sprite = BtSprite::SPARK, .phase = looped(shot.frame, BEAM_LOOP)};
    case std::to_underlying(BtSprite::LUZI_BOLT):
        return Look{.sprite = BtSprite::LUZI_BOLT,
                    .phase = levelled(pointing(shot.target_x - shot.x, shot.target_y - shot.y))};
    default:
        return std::nullopt;
    }
}

// Such a line, or the E.M.P. Grenade's ring growing.
void draw_shown(const ProjectileScene& shot, const renderer::SortKey& key, renderer::DrawList& list) {
    if (const std::optional<Look> beam = beam_look(shot)) {
        draw_links(key, shot.x, shot.y, shot.target_x, shot.target_y, BEAM_GAP, *beam, list);
        return;
    }

    const std::int32_t age = std::clamp(shot.bt.age, 0, sim::SHOWN_FRAMES - 1);
    static_cast<void>(list.push(renderer::WorldSprite{.key = key,
                                                      .x = shot.x,
                                                      .y = shot.y,
                                                      .sprite = static_cast<std::uint32_t>(shot.look.sprite),
                                                      .phase = age * Fixed::ONE_RAW / sim::SHOWN_FRAMES}));
}

// The middle of a die's face's part of its strip.
std::int32_t face_phase(std::int32_t face) {
    constexpr std::int32_t FACES = 6;
    return ((2 * std::clamp(face, 1, FACES)) - 1) * Fixed::ONE_RAW / (2 * FACES);
}

// The looks of those drawn where they are.
std::optional<Look> look_of(const ProjectileScene& shot) {
    const bool back = shot.direction < 0;
    switch (shot.flight) {
    case sim::Flight::COW:
        return Look{
            .sprite = BtSprite::DIVE_COW, .phase = looped(shot.frame, COW_LOOP), .mirrored = shot.speed_x.raw() < 0};
    case sim::Flight::TELEPORT_BOLT:
        return Look{.sprite = BtSprite::TELEPORT_BOLT, .phase = looped(shot.frame, BOLT_LOOP)};
    case sim::Flight::DICE_LYING:
        return Look{.sprite = BtSprite::DICE_FACE, .phase = face_phase(shot.bt.face)};
    case sim::Flight::CHARM:
        return Look{.sprite = BtSprite::CHARM_GOOD};
    case sim::Flight::CHARM_STANDING:
        return Look{.sprite = back ? BtSprite::CHARM_EVIL : BtSprite::CHARM_GOOD,
                    .phase = looped(shot.frame, CHARM_LOOP)};
    case sim::Flight::FLARE:
        return Look{.sprite = BtSprite::FLARE_SPIN, .phase = looped(shot.frame, FLARE_SPIN_LOOP)};
    case sim::Flight::FLARE_BURNING:
        return Look{.sprite = BtSprite::FLARE, .phase = looped(shot.frame, FLARE_LOOP)};
    case sim::Flight::VOODOO:
    case sim::Flight::VOODOO_STANDING:
        return Look{.sprite = BtSprite::VOODOO_DOLL, .phase = looped(shot.frame, DOLL_LOOP)};
    case sim::Flight::COMET:
        return Look{.sprite = BtSprite::COMET, .phase = looped(shot.frame, COMET_LOOP), .mirrored = back};
    case sim::Flight::DRONE:
        return Look{.sprite = BtSprite::DRONE, .phase = looped(shot.frame, DRONE_LOOP), .mirrored = back};
    case sim::Flight::ROPE_SHEEP:
        return Look{.sprite = BtSprite::ROPE_SHEEP, .mirrored = back};
    case sim::Flight::STINGER:
    case sim::Flight::STINGER_SET:
        return Look{.sprite = BtSprite::STINGER_TIP, .phase = HALF_TURN};
    case sim::Flight::SWITCHED_OFF:
        return Look{.sprite = shot.bt.left == std::to_underlying(sim::Flight::SENTRY_ARMED) ? BtSprite::SENTRY_BROKEN
                              : back                                                        ? BtSprite::MAGNET_REPEL
                                                                                            : BtSprite::MAGNET_ATTRACT};
    case sim::Flight::BALLISTIC:
        if (shot.look.sprite != std::to_underlying(BtSprite::W1_ROCKET)) {
            return std::nullopt;
        }

        return Look{.sprite = BtSprite::W1_ROCKET, .phase = looped(shot.frame, ROCKET_LOOP)};
    default:
        return std::nullopt;
    }
}

}  // namespace

bool draw_bt_shot(const ProjectileScene& shot, const renderer::SortKey& key, renderer::DrawList& list) {
    switch (shot.flight) {
    case sim::Flight::LASH:
        draw_lash(shot, key, list);
        return true;
    case sim::Flight::SWINGER:
        draw_boggy(shot, key, list);
        return true;
    case sim::Flight::MONKEY:
        draw_monkey(shot, key, list);
        return true;
    case sim::Flight::COW_PLANE:
        draw_plane(shot, key, list);
        return true;
    case sim::Flight::SHOWN:
        draw_shown(shot, key, list);
        return true;
    case sim::Flight::ROCKET_WAITING:
        put(list, key, shot.target_x, Fixed::from_int(shot.water_level - SUBMARINE_LIFT),
            {.sprite = BtSprite::SUBMARINE, .phase = looped(shot.frame, SUBMARINE_LOOP)});
        return true;
    case sim::Flight::SWAP:
    case sim::Flight::SHIELD:
    case sim::Flight::CRATE_DROP:
        // They act at once, and are nowhere themselves.
        return true;
    default:
        break;
    }

    const std::optional<Look> look = look_of(shot);
    if (!look || shot.drowned) {
        return false;
    }

    put(list, key, shot.x, shot.y, *look);
    return true;
}

std::optional<std::int32_t> turns_to_wait(const ProjectileScene& shot) {
    return shot.flight == sim::Flight::ROCKET_WAITING ? std::optional(shot.bt.turns) : std::nullopt;
}

}  // namespace wh::renderer::match_view
