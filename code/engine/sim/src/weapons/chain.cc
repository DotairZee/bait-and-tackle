// SPDX-License-Identifier: GPL-3.0-or-later
#include <weapons/chain.hh>

#include <match/registry.hh>
#include <match/send.hh>
#include <weapons/projectile.hh>
#include <weapons/projectile_sound.hh>
#include <weapons/set_down.hh>
#include <weapons/weapon_settings.hh>
#include <weapons/worms_at_hand.hh>

#include <wh/ids/bt_sound_ids.hh>
#include <wh/ids/bt_sprite_ids.hh>
#include <wh/math/distance.hh>
#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/messages/push.hh>

#include <algorithm>
#include <cstdint>
#include <utility>
#include <variant>
#include <vector>

namespace wh::sim {

namespace {

using math::Fixed;

// Nearer than this behind one that goes slower or lies on land, only so much of
// the difference in their run is left each frame: it comes down behind that
// one, not onto it.
constexpr std::int32_t SLOWS_WITHIN = 30;
constexpr std::int32_t KEPT_RUN_PERCENT = 60;
// The cord changes its speed by no more than this a frame, in pixels.
constexpr std::int32_t MOST_PULL = 12;
// A stinger left hanging in the air stays where it is after so long.
constexpr std::int32_t HANGS_MS = 3000;
// A sting throws a worm up, and away from the stinger, in pixels a frame.
constexpr std::int32_t STING_LIFT = 3;
constexpr std::int32_t STING_PUSH = 1;

// All of a chain keep the frame its first was launched in, in the place of a
// target, which a launched shot has none of. Not each other's ids: the
// checksum is of these words, and the objects are numbered anew where an
// instant replay puts the match back, which a recording played back does not.
void name_chain(ProjectileBlock& first, std::uint32_t frame) {
    first.launch.target_x = Fixed::from_raw(static_cast<std::int32_t>(frame));
}

bool of_one_chain(const ProjectileBlock& one, const ProjectileBlock& other) {
    return fragments_of(one) == Fragments::CHAIN && fragments_of(other) == Fragments::CHAIN &&
           one.launch.target_x == other.launch.target_x;
}

bool is_lit(const ProjectileBlock& block) { return block.shot.fuse_ms == LICK_FUSE_MS; }

bool lies(const Projectile& shot) { return shot.entity.block.settle_hold != 0; }

// The next goes the way this one went, from where it was launched.
void let_go_next(Projectile& projectile, MatchDelivery& delivery) {
    ProjectileBlock& block = projectile.block;
    ShotSet next{.shape = block.shape,
                 .fixed_power_percent = block.fixed_power_percent,
                 .fuse_ticks = block.fuse_ticks,
                 .first_shot = block.first_shot,
                 .fragments = block.fragments,
                 .second_shot = block.second_shot};
    --next.fragments[chain_fragment::LEFT];
    ++next.fragments[chain_fragment::PLACE];
    // Only the first is heard.
    next.fragments[fragment::SOUND] = 0;
    block.fragments[chain_fragment::LEFT] = 0;
    const LaunchParams launch = block.launch;
    drop_projectile(delivery, find_registered(delivery.context().objects, 0, RegistryKind::LAUNCHER), next, launch);
}

// Whether it is time for the next.
bool next_is_due(const Projectile& projectile) {
    const ProjectileBlock& block = projectile.block;
    if (chain_let_go(block)) {
        return false;
    }

    const EntityBlock& entity = projectile.entity.block;
    const Fixed gone = math::distance(entity.x - block.launch.x, entity.y - block.launch.y);
    // By its next frame there would be more than that.
    const Fixed step = math::distance(entity.speed_x, entity.speed_y);
    return block.dig_time >= CHAIN_GAP_FRAMES || gone + step > Fixed::from_int(CHAIN_CORD);
}

// The cord to the one ahead: it gives way to nothing past its length.
void hold_by_cord(EntityBlock& entity, const Projectile& ahead, std::int32_t logic_version) {
    const EntityBlock& other = ahead.entity.block;
    const Fixed run = lies(ahead) ? Fixed{} : other.speed_x;
    const Fixed fall = lies(ahead) ? Fixed{} : other.speed_y;
    Fixed across = other.x - entity.x;
    Fixed down = other.y - entity.y;
    if (across.whole() < SLOWS_WITHIN && across.whole() > -SLOWS_WITHIN) {
        entity.speed_x = run + Fixed::from_raw((entity.speed_x - run).raw() / 100 * KEPT_RUN_PERCENT);
    }

    const Fixed over = math::normalize(across, down, logic_version) - Fixed::from_int(CHAIN_CORD);
    if (over <= Fixed{}) {
        return;
    }

    const Fixed closing = (across * (entity.speed_x - run)) + (down * (entity.speed_y - fall));
    const Fixed pull = std::min(over - closing, Fixed::from_int(MOST_PULL));
    if (pull > Fixed{}) {
        entity.speed_x += across * pull;
        entity.speed_y += down * pull;
    }
}

// Every stinger of the chain that `one` is of: those that lie, and
// whether any is still on its way.
struct Chain {
    std::vector<ObjectId> lying;
    bool on_its_way = false;
};

Chain chain_of(const MatchState& match, const ProjectileBlock& one) {
    Chain chain;
    for (const auto& node : match.objects) {
        const auto* const shot = std::get_if<Projectile>(&node.kind);
        if (shot == nullptr || node.removed || !of_one_chain(one, shot->block)) {
            continue;
        }

        if (shot->block.shot.flight == Flight::STINGER_SET) {
            chain.lying.push_back(node.id);
        } else {
            chain.on_its_way = true;
        }
    }

    return chain;
}

bool in_reach(const EntityBlock& stinger, const EntityBlock& worm) {
    const std::int64_t dx = std::int64_t{worm.x.whole()} - stinger.x.whole();
    const std::int64_t dy = std::int64_t{worm.y.whole()} - stinger.y.whole();
    return (dx * dx) + (dy * dy) <= std::int64_t{STINGER_REACH} * STINGER_REACH;
}

// The first of them within reach of the worm.
const Projectile* near_worm(const MatchState& match, const std::vector<ObjectId>& stingers, const Worm& worm) {
    for (const ObjectId id : stingers) {
        const Projectile& stinger = match.objects.get<Projectile>(id);
        if (in_reach(stinger.entity.block, worm.entity.block)) {
            return &stinger;
        }
    }

    return nullptr;
}

// Stings each worm near the chain, and has the whole of it go off when there
// was one.
void sting_with(const std::vector<ObjectId>& stingers, MatchDelivery& delivery) {
    MatchState& match = delivery.context();

    struct Stung {
        ObjectId worm = NO_OBJECT;
        Push push{};
    };

    std::vector<Stung> stung;
    for (const ObjectId id : worms_in_play(match)) {
        const Worm& worm = match.objects.get<Worm>(id);
        if (const Projectile* const stinger = near_worm(match, stingers, worm)) {
            const EntityBlock& at = stinger->entity.block;
            const std::int32_t away = worm.entity.block.x < at.x ? -STING_PUSH : STING_PUSH;
            stung.push_back({.worm = id,
                             .push = {.kind = PushKind::DRAGON_BALL,
                                      .x = at.x,
                                      .y = at.y,
                                      .dx = Fixed::from_int(away).raw(),
                                      .dy = -Fixed::from_int(STING_LIFT).raw(),
                                      .damage = STINGER_DAMAGE,
                                      .team = stinger->block.dig_time}});
        }
    }

    if (stung.empty()) {
        return;
    }

    for (const ObjectId id : stingers) {
        Projectile& stinger = match.objects.get<Projectile>(id);
        stinger.block.dig_frames = STING_FRAMES;
        queue_bt_sound(delivery, stinger.entity.block, ids::BtSound::STING);
    }

    for (const Stung& each : stung) {
        send_to(delivery, each.worm, each.push);
    }
}

}  // namespace

ObjectId chain_ahead(const MatchState& match, const ProjectileBlock& block) {
    if (fragments_of(block) != Fragments::CHAIN || block.fragments[chain_fragment::PLACE] == 0) {
        return NO_OBJECT;
    }

    const auto ahead = std::ranges::find_if(match.objects, [&block](const auto& node) {
        const auto* const shot = std::get_if<Projectile>(&node.kind);
        // The cord parts where one sinks.
        return shot != nullptr && !node.removed && shot->entity.block.drowned == 0 &&
               of_one_chain(block, shot->block) &&
               shot->block.fragments[chain_fragment::PLACE] == block.fragments[chain_fragment::PLACE] - 1;
    });
    return ahead != match.objects.end() ? ahead->id : NO_OBJECT;
}

bool chain_let_go(const ProjectileBlock& block) {
    return fragments_of(block) != Fragments::CHAIN || block.fragments[chain_fragment::LEFT] == 0;
}

void chain_frame(Projectile& projectile, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    EntityBlock& entity = projectile.entity.block;
    const bool lick = is_lick_ball(block.shot);
    if (block.dig_time == 0 && block.fragments[chain_fragment::PLACE] == 0) {
        name_chain(block, match.data.frame.frame);
        if (lick) {
            // Each lick takes its own share of a worm.
            match.bt.licked = {};
        }
    }

    ++block.dig_time;
    const ObjectId ahead_id = chain_ahead(match, block);
    const Projectile* const ahead = ahead_id != NO_OBJECT ? &match.objects.get<Projectile>(ahead_id) : nullptr;
    if (lick && !is_lit(block)) {
        if (ahead != nullptr && is_lit(ahead->block)) {
            block.shot.fuse_ms = LICK_FUSE_MS;
            block.fuse_left_ms = ahead->block.fuse_left_ms + LICK_GAP_MS;
        } else if (lies(projectile)) {
            block.shot.fuse_ms = LICK_FUSE_MS;
            block.fuse_left_ms = LICK_FUSE_MS;
        }
    }

    if (ahead != nullptr && !lies(projectile) && entity.drowned == 0) {
        hold_by_cord(entity, *ahead, match.settings.logic_version);
        if (!lick && lies(*ahead)) {
            block.fuse_left_ms = std::min(block.fuse_left_ms, HANGS_MS);
        }
    }

    if (next_is_due(projectile)) {
        let_go_next(projectile, delivery);
    }
}

bool is_lick_ball(const ShotConfig& shot) {
    return shot.flight == Flight::STICKY && shot.sprite == std::to_underlying(ids::BtSprite::LICK_BALL);
}

std::int32_t licked_hit(MatchState& match, const WormBlock& worm, std::int32_t hit) {
    if (!match.bt.lick_bursts) {
        return hit;
    }

    std::uint8_t& taken = match.bt.licked.at(worm.team - 1).at(worm.slot - 1);
    const std::int32_t left = std::clamp(hit, 0, LICK_MOST - taken);
    taken = static_cast<std::uint8_t>(taken + left);
    return left;
}

void stick_stinger(Projectile& projectile, MatchDelivery& delivery) {
    projectile.block.fuse_left_ms = 1;
    projectile.block.surfaced = STINGER_ARMS_FRAMES;
    projectile.block.dig_frames = 0;
    stay_as(projectile, Flight::STINGER_SET, delivery);
}

bool stinger_frame(Projectile& projectile, MatchDelivery& delivery) {
    const MatchState& match = delivery.context();
    ProjectileBlock& block = projectile.block;
    if (projectile.entity.block.drowned != 0) {
        return false;
    }

    stand_on_land(match, projectile);
    if (block.dig_frames > 0) {
        --block.dig_frames;
        return block.dig_frames > 0;
    }

    if (block.surfaced > 0) {
        --block.surfaced;
        return true;
    }

    if (const Chain chain = chain_of(match, block); !chain.on_its_way) {
        sting_with(chain.lying, delivery);
    }

    return true;
}

}  // namespace wh::sim
