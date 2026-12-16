// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's path search: from where its worm stands, every place it can
// walk to, a pixel a step, climbing or dropping up to 8 pixels, and the
// places it reaches by dropping off an edge or by a jump or a backflip from
// where a walk stopped. Every 16th new place becomes a spot to stand at,
// with the walk to it from the start written into the computer's path. The
// search goes depth first, right then left, and pauses every 40 steps until
// the next frame; a worm that moves meanwhile ends it.
#include <computer/computer.hh>
#include <computer/thinking.hh>
#include <match/registry.hh>
#include <world/collision.hh>
#include <world/physics.hh>

#include <wh/math/fixed.hh>
#include <wh/math/wrapping.hh>
#include <wh/sim/state/layer.hh>
#include <wh/sim/state/worm_state.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace wh::sim {

namespace {

using math::Fixed;
using math::wrapping_add;
using math::wrapping_sub;

constexpr std::int32_t PIXEL = 0x10000;
constexpr std::int32_t STEPS_A_PAUSE = 0x28;
constexpr std::int32_t STEP_CLIMB = 8;            // pixels a walking step climbs or drops
constexpr std::int32_t WATER_MARGIN = 16;         // pixels above the water a place must be
constexpr std::int32_t STEPS_A_DANGER_CHECK = 4;
constexpr std::int32_t PLACES_A_SPOT = 16;
constexpr std::int32_t MOST_SPOTS = 0x80;
constexpr std::int32_t PATH_SIZE = 0x2000;

// The jump that starts once a walk stops: once the walk has unwound this
// many places back, from the first place there where the worm can stand.
constexpr std::int32_t DANGER_TRIGGER = 8;
constexpr std::int32_t WALL_TRIGGER = 16;

// The moves of a path's records.
constexpr std::int32_t MOVE_DROP = 4;
constexpr std::int32_t MOVE_JUMP = 2;
constexpr std::int32_t MOVE_BACKFLIP = 3;

// A worm can stand where it walks 3 pixels each way without its height
// changing more than 4.
constexpr std::int32_t STAND_STEPS = 3;
constexpr std::int32_t STAND_HEIGHT = 4 * PIXEL;

// Danger: so much a pixel nearer than these to a live mine and to a fire.
constexpr std::int32_t MINE_REACH = 0x38;
constexpr std::int32_t FIRE_REACH = 0x24;

// The launches, 16.16 a step: the jump at 60 degrees and the backflip at 80,
// both at 4.5 pixels a step, as the game's sine table gives them.
constexpr std::int32_t JUMP_SPEED_X = 0x24009;
constexpr std::int32_t JUMP_SPEED_Y = -0x3E598;
constexpr std::int32_t BACKFLIP_SPEED_X = 0xC817;
constexpr std::int32_t BACKFLIP_SPEED_Y = -0x46E79;

// A jump's flight: 63 steps; it lands falling from 1 to 8 pixels a step
// with ground within 2 pixels below.
constexpr std::int32_t FLIGHT_STEPS = 63;
constexpr std::int32_t LANDING_FALL = PIXEL;
constexpr std::int32_t TOO_FAST = 8 * PIXEL;
constexpr std::int32_t LANDING_REACH = 2 * PIXEL;

// The fastest a drop may land: 8 pixels a step.
constexpr std::int32_t FASTEST_FALL = 8 * PIXEL;

// The walk frame's steps.
constexpr std::int32_t WALK_START = 0;
constexpr std::int32_t WALK_RESUMED = 1;
constexpr std::int32_t WALK_WALKED = 2;
constexpr std::int32_t WALK_DROPPED = 3;
constexpr std::int32_t WALK_DROPPED_BACK = 4;
constexpr std::int32_t WALK_JUMPED = 5;

constexpr std::int32_t JUMPS = 4;

std::int32_t pixels(std::int32_t fixed) { return fixed >> 16; }

std::int32_t to_fixed(std::int32_t pixels) {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(pixels) << 16U);
}

// The low 32 bits of a 16.16 product, its 64 bits shifted down.
std::int32_t product(std::int32_t a, std::int32_t b) {
    return static_cast<std::int32_t>((static_cast<std::int64_t>(a) * static_cast<std::int64_t>(b)) >> 16);
}

struct Search {
    MatchState& match;
    Computer& computer;
    PathSearch& state;

    [[nodiscard]] EntityBlock& worm() const { return match.objects.get<Worm>(state.worm).entity.block; }

    // Whether the worm's shape meets something at (x, y).
    [[nodiscard]] bool blocked_at(std::int32_t x, std::int32_t y) const {
        return find_collision_at(match, state.worm, Fixed::from_raw(x), Fixed::from_raw(y)) != NO_OBJECT;
    }

    // A walking step from (x, y), which moves them when it moves.
    [[nodiscard]] Slide walk_step(std::int32_t dx, std::int32_t& x, std::int32_t& y) const {
        Fixed fx = Fixed::from_raw(x);
        Fixed fy = Fixed::from_raw(y);
        const Slide slid = slide_x(match, state.worm, Fixed::from_raw(dx), fx, fy, state.climb);
        x = fx.raw();
        y = fy.raw();
        return slid;
    }

    [[nodiscard]] bool can_stand(std::int32_t x, std::int32_t y) const {
        for (const std::int32_t side : {-PIXEL, PIXEL}) {
            std::int32_t at_x = x;
            std::int32_t at_y = y;

            for (std::int32_t step = 0; step < STAND_STEPS; ++step) {
                if (walk_step(side, at_x, at_y) != Slide::MOVED ||
                    math::wrapping_abs(wrapping_sub(at_y, y)) > STAND_HEIGHT) {
                    return false;
                }
            }
        }

        return true;
    }

    // Whether the search has been at the place; the place's x and y are
    // compared as given with the places' pixels.
    [[nodiscard]] bool visited(std::int32_t x, std::int32_t y) const {
        const auto count = std::min(state.visited_count, PATH_PLACES);

        for (std::int32_t at = 0; at < count; ++at) {
            const PathPlace& place = state.visited[static_cast<std::size_t>(at)];
            if (place.x == x && place.y == y) {
                return true;
            }
        }

        return false;
    }

    // The danger at (x, y): for each live mine nearer than 56 pixels and
    // each fire nearer than 36, the pixels it is nearer by. Each axis's
    // distance is its 16.16 difference rounded down to a pixel, then made
    // positive.
    [[nodiscard]] std::int32_t danger(std::int32_t x, std::int32_t y) const {
        const auto near = [&](std::int32_t at_x, std::int32_t at_y, std::int32_t reach) {
            const std::int32_t distance =
                std::abs(pixels(wrapping_sub(x, at_x))) + std::abs(pixels(wrapping_sub(y, at_y)));
            return distance < reach ? reach - distance : 0;
        };
        std::int32_t sum = 0;

        for (const ObjectId id : match.transient.mines) {
            if (id == NO_OBJECT) {
                continue;
            }

            const Mine& mine = match.objects.get<Mine>(id);
            if (mine.block.dud == 0) {
                sum = wrapping_add(sum, near(mine.entity.block.x.raw(), mine.entity.block.y.raw(), MINE_REACH));
            }
        }

        std::int32_t fires = 0;
        for (const ObjectId id : match.transient.fires) {
            if (id != NO_OBJECT) {
                const FireBlock& fire = match.objects.get<Fire>(id).block;
                fires = wrapping_add(fires, near(fire.x.raw(), fire.y.raw(), FIRE_REACH));
            }
        }

        return wrapping_add(sum, fires);
    }

    // The danger measured as the walk goes: its count starts again.
    [[nodiscard]] std::int32_t danger_again(std::int32_t x, std::int32_t y) const {
        state.since_danger = 0;
        return danger(x, y);
    }

    void push(std::int32_t x, std::int32_t y, std::int32_t move) const {
        state.path[static_cast<std::size_t>(state.depth)] = {.x = static_cast<std::int16_t>(x),
                                                             .y = static_cast<std::int16_t>(y),
                                                             .move = static_cast<std::int16_t>(move)};
        ++state.depth;
    }

    void pop() const { --state.depth; }

    // A step of the search: every 40th pauses until the next frame. Whether
    // it pauses.
    [[nodiscard]] bool tick() const {
        --state.countdown;
        if (state.countdown > 0) {
            return false;
        }

        state.countdown = STEPS_A_PAUSE;
        return true;
    }

    // After a pause: a worm that moved meanwhile ends the search.
    void resumed() const {
        if (physically_active(worm())) {
            state.abort = 1;
        }
    }

    void fault() const {
        match.data.random.game_state = GameState::FAULT;
        state.abort = 1;
    }

    [[nodiscard]] std::array<ComputerSpot, COMPUTER_SPOTS>& spots() const {
        return state.route != 0 ? computer.block.route : computer.block.spots;
    }

    // A spot at pixel (x, y): the path from the start, records of the same
    // move nearer than 16 pixels to the last kept one left out, is laid out
    // in the match's scratch, padded to whole 4 bytes, and copied into the
    // computer's path. Whether it was kept.
    // Only a walk with room for more spots, and the start, record one.
    bool record_spot(std::int32_t x, std::int32_t y) const {
        ComputerSpot& spot = spots()[static_cast<std::size_t>(state.spot_count)];
        spot.x = static_cast<std::int16_t>(x);
        spot.y = static_cast<std::int16_t>(y);
        auto& scratch = match.transient.computer_scratch;
        std::size_t size = 0;
        const auto write = [&](std::int32_t at_x, std::int32_t at_y, std::int32_t move) {
            const auto word_x = static_cast<std::uint16_t>(at_x);
            const auto word_y = static_cast<std::uint16_t>(at_y);
            scratch[size] = static_cast<std::uint8_t>(word_x & 0xFFU);
            scratch[size + 1] = static_cast<std::uint8_t>(word_x >> 8U);
            scratch[size + 2] = static_cast<std::uint8_t>(word_y & 0xFFU);
            scratch[size + 3] = static_cast<std::uint8_t>(word_y >> 8U);
            scratch[size + 4] = static_cast<std::uint8_t>(move);
            size += RECORD_BYTES;
        };
        std::size_t kept = 0;

        for (std::size_t at = 0; at < static_cast<std::size_t>(state.depth); ++at) {
            if (scratch.size() - size < RECORD_ROOM) {
                return false;
            }

            const PathEntry& entry = state.path[at];
            if (at != 0) {
                const PathEntry& last = state.path[kept];
                const std::int32_t distance = std::abs(entry.y - last.y) + std::abs(entry.x - last.x);
                if (state.path[at - 1].move == entry.move && distance < PLACES_A_SPOT) {
                    continue;
                }
            }

            write(entry.x, entry.y, entry.move);
            kept = at;
        }

        write(x, y, 0);
        const auto padded = static_cast<std::int32_t>((size + 4) & ~std::size_t{3});
        const std::int32_t start = state.write_at;
        if (start + padded > PATH_SIZE) {
            state.write_at = PATH_SIZE;
            return false;
        }

        state.write_at = start + padded;
        if (start < 0) {
            return false;
        }

        std::copy_n(scratch.begin(), padded, computer.block.path.begin() + start);
        spot.walk = start;
        ++state.spot_count;
        return true;
    }

    static constexpr std::size_t RECORD_BYTES = 5;
    static constexpr std::size_t RECORD_ROOM = 16;  // room a record needs left in the scratch
};

Search search_of(Computer& computer, MatchDelivery& delivery) {
    return {.match = delivery.context(), .computer = computer, .state = computer.run.search};
}

// How deep a drop the walk takes: how far something falls from rest before
// its speed reaches 8 pixels a step, in whole pixels. In WA.exe a gravity of
// 0 or less never finishes; here it gives no drop.
std::int32_t deepest_drop(std::int32_t gravity) {
    if (gravity >= FASTEST_FALL || gravity <= 0) {
        return 0;
    }

    std::int32_t fallen = 0;
    std::int32_t speed = 0;

    do {
        fallen += speed;
        speed += gravity;
    } while (gravity + speed < FASTEST_FALL);

    return pixels(fallen);
}

// The worm's cannot_walk byte, as its last answer has it: the third byte of
// the answer's word 16.
constexpr std::size_t CANNOT_WALK_WORD = 16;
constexpr std::uint32_t CANNOT_WALK_SHIFT = 16;

std::int32_t cannot_walk(const ComputerBlock& block) {
    return static_cast<std::int32_t>(
        (static_cast<std::uint32_t>(block.worm_answer[CANNOT_WALK_WORD]) >> CANNOT_WALK_SHIFT) & 0xFFU);
}

// The worm states the search starts in.
bool searches_from(std::int32_t state) {
    switch (static_cast<WormState>(state)) {
    case WormState::IDLE:
    case WormState::AIMING:
    case WormState::STUCK:
    case WormState::IDLE_BLOCKED:
        return true;
    default:
        return false;
    }
}

// The jumps from a walk's place, in order: a jump the walk's way, a
// backflip the walk's way, a jump back and a backflip back. Each starts
// from the place's pixel, with the jump's move on the path while it flies.
Flowed next_jump(PathWalkFrame& frame, Computer& computer, const Search& search) {
    if (frame.jump == JUMPS) {
        return give(0);
    }

    const bool backflip = (frame.jump % 2) != 0;
    const std::int32_t direction = frame.jump < 2 ? frame.direction : -frame.direction;
    const std::int32_t x = pixels(frame.x);
    const std::int32_t y = pixels(frame.y);
    search.push(x, y, (backflip ? MOVE_BACKFLIP : MOVE_JUMP) * direction);
    ++frame.jump;
    return call(computer, PathJumpFrame{.x = x,
                                        .y = y,
                                        .speed_x = (backflip ? BACKFLIP_SPEED_X : JUMP_SPEED_X) * direction,
                                        .speed_y = backflip ? BACKFLIP_SPEED_Y : JUMP_SPEED_Y,
                                        .direction = direction,
                                        .penalty = frame.penalty,
                                        .gravity = search.match.world.water.gravity});
}

// The walk's end: its place leaves the path. A walk that stopped (at a
// wall, or at danger) starts jumps once enough places have unwound to where
// the worm can stand; the place's x and y are where its own step took it.
Flowed walk_tail(PathWalkFrame& frame, Computer& computer, const Search& search) {
    PathSearch& state = search.state;
    search.pop();
    if (state.jump_trigger == 0) {
        return give(0);
    }

    ++state.unwound;
    if (state.unwound < state.jump_trigger || !search.can_stand(frame.x, frame.y)) {
        return give(0);
    }

    state.jump_trigger = 0;
    state.unwound = 0;
    frame.jump = 0;
    frame.at = WALK_JUMPED;
    return next_jump(frame, computer, search);
}

// Off an edge: the ground is looked for a pixel at a time below, as deep as
// a drop may be; danger found on the way gives the drop up. A new place
// there is walked from both ways, with the point past the edge on the path.
Flowed drop(PathWalkFrame& frame, Computer& computer, const Search& search, std::int32_t place_y) {
    PathSearch& state = search.state;
    std::int32_t depth = 0;

    while (depth < state.deepest_drop) {
        if (search.blocked_at(frame.x, wrapping_add(frame.y, to_fixed(depth + 1)))) {
            break;
        }

        ++state.since_danger;
        ++depth;
        if (state.since_danger >= STEPS_A_DANGER_CHECK &&
            search.danger_again(frame.x, wrapping_add(frame.y, to_fixed(depth))) > frame.penalty) {
            depth = state.deepest_drop;
        }
    }

    if (depth < state.deepest_drop && !search.visited(pixels(frame.x), place_y + depth)) {
        if (state.depth < PATH_DEPTH) {
            search.push(pixels(frame.x), place_y, MOVE_DROP);
            state.jump_trigger = 0;
            frame.drop = depth;
            frame.at = WALK_DROPPED;
            return call(computer, PathWalkFrame{.x = frame.x,
                                                .y = wrapping_add(frame.y, to_fixed(depth)),
                                                .direction = frame.direction,
                                                .penalty = frame.penalty});
        }

        // The path is full. Before logic version 252 the point past the edge
        // goes in all the same, over the count of places and the first
        // place's x; a count that is then small faults the match.
        state.jump_trigger = 0;
        if (!search.match.settings.rules().computer_search_depth_kept()) {
            state.visited_count = wrapping_add(
                static_cast<std::int32_t>(static_cast<std::uint32_t>(frame.y) & 0xFFFF0000U), pixels(frame.x));
            state.visited.front().x = MOVE_DROP;
            if (state.visited_count < PATH_PLACES) {
                search.fault();
                return give(0);
            }
        }
    }

    state.jump_trigger = 0;
    return walk_tail(frame, computer, search);
}

// A place of the walk: unless the search is over, full, in the water's
// reach or somewhere it has been, it is taken, and the worm steps on.
Flowed walk_place(PathWalkFrame& frame, Computer& computer, const Search& search) {
    PathSearch& state = search.state;
    MatchState& match = search.match;
    if (state.abort != 0 || state.spot_count >= MOST_SPOTS || state.write_at >= PATH_SIZE) {
        return give(0);
    }

    const std::int32_t place_x = pixels(frame.x);
    const std::int32_t place_y = pixels(frame.y);
    if (place_y >= match.data.frame.water_level - WATER_MARGIN) {
        return give(0);
    }

    // A place must stand on something.
    if (!search.blocked_at(frame.x, wrapping_add(frame.y, PIXEL))) {
        state.abort = 1;
        return give(0);
    }

    if (state.visited_count >= PATH_PLACES || state.depth >= PATH_DEPTH) {
        return give(0);
    }

    const bool been = match.settings.rules().computer_search_knows_places() ? search.visited(place_x, place_y)
                                                                            : search.visited(frame.x, frame.y);
    if (been) {
        return give(0);
    }

    ++state.new_places;
    if (state.new_places >= PLACES_A_SPOT) {
        state.new_places = 0;
        search.record_spot(place_x, place_y);
    }

    state.visited[static_cast<std::size_t>(state.visited_count)] = {.x = static_cast<std::int16_t>(place_x),
                                                                    .y = static_cast<std::int16_t>(place_y)};
    ++state.visited_count;
    search.push(place_x, place_y, frame.direction);

    const Slide slid = search.walk_step(to_fixed(frame.direction), frame.x, frame.y);
    if (slid == Slide::MOVED) {
        ++state.since_danger;
        state.jump_trigger = 0;
        const std::int32_t danger =
            state.since_danger >= STEPS_A_DANGER_CHECK ? search.danger_again(frame.x, frame.y) : frame.penalty;
        if (danger > frame.penalty) {
            state.jump_trigger = DANGER_TRIGGER;
            return walk_tail(frame, computer, search);
        }

        frame.at = WALK_WALKED;
        return call(computer,
                    PathWalkFrame{.x = frame.x, .y = frame.y, .direction = frame.direction, .penalty = danger});
    }

    if (slid == Slide::BLOCKED) {
        state.jump_trigger = WALL_TRIGGER;
        return walk_tail(frame, computer, search);
    }

    return drop(frame, computer, search, place_y);
}

}  // namespace

Flowed step(FindSpotsFrame& frame, Computer& computer, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ComputerBlock& block = computer.block;

    if (frame.at == 0) {
        const ObjectId worm = find_worm(match.objects, block.team, computer_turn_worm(match, block.team));
        EntityBlock& entity = match.objects.get<Worm>(worm).entity.block;
        frame.collides_with = entity.collides_with;
        entity.collides_with &= ~(layer_bit(Layer::CRATES) | layer_bit(Layer::UNKNOWN_12));
        computer.run.search.write_at = block.search_word;
        if (frame.route == 0) {
            block.search_word = 0;
            block.route_count = 0;
            computer.run.search.write_at = 0;
        }

        computer.run.search.route = frame.route;
        computer.run.search.worm = worm;
        frame.at = 1;
        return call(computer, PathSearchFrame{.x = frame.x, .y = frame.y, .cannot_walk = cannot_walk(block)});
    }

    const std::int32_t found = returned(computer);
    if (frame.route == 0) {
        block.spot_count = found;
    } else {
        block.route_count = found;
    }

    match.objects.get<Worm>(computer.run.search.worm).entity.block.collides_with = frame.collides_with;
    return give(found > 0 ? 1 : 0);
}

Flowed step(PathSearchFrame& frame, Computer& computer, MatchDelivery& delivery) {
    const Search search = search_of(computer, delivery);
    PathSearch& state = search.state;

    switch (frame.at) {
    case 0: {
        const EntityBlock& worm = search.worm();
        if (physically_active(worm) || !searches_from(worm.state) ||
            !search.blocked_at(frame.x, wrapping_add(frame.y, PIXEL))) {
            return give(0);
        }

        state.depth = 0;
        state.visited_count = 0;
        state.jump_trigger = 0;
        state.unwound = 0;
        state.since_danger = 0;
        state.new_places = 0;
        state.spot_count = 0;
        state.countdown = 0;
        state.abort = 0;
        state.deepest_drop = deepest_drop(search.match.world.water.gravity);
        state.climb = STEP_CLIMB;
        search.record_spot(pixels(frame.x), pixels(frame.y));
        frame.penalty = search.danger(frame.x, frame.y);
        if (frame.cannot_walk != 0) {
            frame.at = 2;
            break;
        }

        frame.at = 1;
        return call(computer, PathWalkFrame{.x = frame.x, .y = frame.y, .direction = 1, .penalty = frame.penalty});
    }
    case 1:
        frame.at = 2;
        return call(computer, PathWalkFrame{.x = frame.x, .y = frame.y, .direction = -1, .penalty = frame.penalty});
    default:
        break;
    }

    if (state.route == 0) {
        computer.block.search_word = state.write_at;
    }

    return give(state.abort != 0 ? 0 : state.spot_count);
}

Flowed step(PathWalkFrame& frame, Computer& computer, MatchDelivery& delivery) {
    const Search search = search_of(computer, delivery);
    PathSearch& state = search.state;

    switch (frame.at) {
    case WALK_START:
        state.unwound = 0;
        if (search.tick()) {
            frame.at = WALK_RESUMED;
            return pause();
        }

        break;
    case WALK_RESUMED:
        search.resumed();
        break;
    case WALK_WALKED:
        return walk_tail(frame, computer, search);
    case WALK_DROPPED:
        state.jump_trigger = 0;
        frame.at = WALK_DROPPED_BACK;
        return call(computer, PathWalkFrame{.x = frame.x,
                                            .y = wrapping_add(frame.y, to_fixed(frame.drop)),
                                            .direction = -frame.direction,
                                            .penalty = frame.penalty});
    case WALK_DROPPED_BACK:
        search.pop();
        state.jump_trigger = 0;
        return walk_tail(frame, computer, search);
    default:
        search.pop();
        state.jump_trigger = 0;
        state.unwound = 0;
        return next_jump(frame, computer, search);
    }

    return walk_place(frame, computer, search);
}

// The jump's flight, a step at a time from the launch pixel: it ends where
// it meets something in the air, or falls too fast; where it lands on a new
// place with no more danger than the walk allowed, and the worm can stand,
// the search walks on from there both ways, with that danger.
Flowed step(PathJumpFrame& frame, Computer& computer, MatchDelivery& delivery) {
    const Search search = search_of(computer, delivery);
    PathSearch& state = search.state;

    switch (frame.at) {
    case 0:
        if (search.tick()) {
            frame.at = 1;
            return pause();
        }

        break;
    case 1:
        search.resumed();
        break;
    case 2:
        frame.at = 3;
        return call(
            computer,
            PathWalkFrame{
                .x = frame.land_x, .y = frame.land_y, .direction = -frame.direction, .penalty = frame.land_penalty});
    default:
        return give(0);
    }

    const std::int32_t start_x = to_fixed(frame.x);
    const std::int32_t start_y = to_fixed(frame.y);
    std::int32_t last_x = frame.x;
    std::int32_t last_y = frame.y;
    std::int32_t last_fixed_y = start_y;

    for (std::int32_t steps = 1; steps <= FLIGHT_STEPS; ++steps) {
        const std::int32_t time = to_fixed(steps);
        const std::int32_t x = wrapping_add(start_x, product(frame.speed_x, time));
        const std::int32_t fallen = product(frame.gravity, product(time, wrapping_add(time, PIXEL))) / 2;
        const std::int32_t y = wrapping_add(wrapping_add(start_y, product(frame.speed_y, time)), fallen);
        const std::int32_t falling = wrapping_sub(y, last_fixed_y);
        last_fixed_y = y;
        if ((pixels(x) != last_x || pixels(y) != last_y) && search.blocked_at(x, y)) {
            return give(0);
        }

        last_x = pixels(x);
        last_y = pixels(y);
        if (falling < LANDING_FALL) {
            continue;
        }

        if (falling >= TOO_FAST) {
            return give(0);
        }

        if (!search.blocked_at(x, wrapping_add(y, LANDING_REACH))) {
            continue;
        }

        std::int32_t land_y = y;
        while (!search.blocked_at(x, wrapping_add(land_y, PIXEL))) {
            land_y = wrapping_add(land_y, PIXEL);
        }

        // A full list of places: a place in it ends the jump; one that is
        // not faults the match.
        if (state.visited_count >= PATH_PLACES) {
            if (!search.visited(pixels(x), pixels(land_y))) {
                search.fault();
            }

            return give(0);
        }

        if (search.visited(pixels(x), pixels(land_y))) {
            return give(0);
        }

        const std::int32_t danger = search.danger(x, land_y);
        if (danger > frame.penalty || !search.can_stand(x, land_y)) {
            return give(0);
        }

        frame.land_x = x;
        frame.land_y = land_y;
        frame.land_penalty = danger;
        frame.at = 2;
        return call(computer, PathWalkFrame{.x = x, .y = land_y, .direction = frame.direction, .penalty = danger});
    }

    return give(0);
}

}  // namespace wh::sim
