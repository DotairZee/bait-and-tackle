// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's path search: the places it walks to, drops to and jumps
// to, the spots it keeps on the way with the walk to each, and its pauses.
#include <computer/thinking.hh>
#include <teams/team_records.hh>

#include <wh/sim/state/worm_state.hh>

#include <support/test_world.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

using namespace wh::sim;
using wh::math::Fixed;
using wh::sim::testing::empty_mask;
using wh::sim::testing::TestWorld;

namespace {

constexpr std::int32_t PIXEL = 0x10000;

struct Record {
    std::int32_t x;
    std::int32_t y;
    std::int32_t move;

    friend bool operator==(const Record&, const Record&) = default;
};

// A ledge from x 100 to 180, its top at y 30, in a landscape 200 by 100,
// with team 1's worm 1 standing on it at x 150, and a gravity of a pixel a
// step, so a drop may be 21 pixels deep.
struct Ledge {
    TestWorld world;
    Computer computer;
    EntityBlock& worm;

    Ledge() : worm(world.place_worm(1, 1, 150, 29)) {
        world.state.landscape.mask = empty_mask(200, 100);
        world.solid(100, 30, 181, 100);
        world.state.world.water.gravity = PIXEL;
        team_record(world.state, 1).active_worm = 1;
        worm.state = static_cast<std::int32_t>(WormState::IDLE);
        computer.block.team = 1;
    }

    // Runs the frame to its end: the frames it paused for.
    template <typename Frame>
    std::int32_t run(Frame frame) {
        computer.run.stack.frames.emplace_back(frame);
        std::int32_t pauses = 0;
        bool paused = true;

        while (paused) {
            world.with_delivery([&](MatchDelivery& delivery) { paused = run_slice(computer, delivery); });
            pauses += paused ? 1 : 0;
        }

        return pauses;
    }

    std::int32_t find_spots(std::int32_t x, std::int32_t y, std::int32_t route = 0) {
        return run(FindSpotsFrame{.x = x * PIXEL, .y = y * PIXEL, .route = route});
    }

    [[nodiscard]] std::int32_t found() const { return computer.run.stack.returned; }

    // The records of the walk at byte `at` of the path, to its end.
    [[nodiscard]] std::vector<Record> walk_at(std::int32_t at) const {
        const auto& path = computer.block.path;
        std::vector<Record> records;

        for (auto byte = static_cast<std::size_t>(at);; byte += 5) {
            const auto word = [&](std::size_t from) {
                return static_cast<std::int16_t>(static_cast<std::uint16_t>(path.at(from) | (path.at(from + 1) << 8U)));
            };
            records.push_back({word(byte), word(byte + 2), static_cast<std::int8_t>(path.at(byte + 4))});
            if (records.back().move == 0) {
                return records;
            }
        }
    }
};

}  // namespace

TEST_CASE("on a ledge the search walks right to its edge, keeping a spot every 16 places", "[computer]") {
    Ledge ledge;
    const std::uint32_t layers = ledge.worm.collides_with;
    CHECK(ledge.find_spots(150, 29) == 1);
    CHECK(ledge.found() == 1);
    const ComputerBlock& block = ledge.computer.block;
    CHECK(block.spot_count == 2);
    CHECK(block.search_word == 20);
    CHECK(block.route_count == 0);
    CHECK(ledge.worm.collides_with == layers);

    // The start, and the 16th place, with the walk there.
    CHECK(block.spots[0].x == 150);
    CHECK(block.spots[0].y == 29);
    CHECK(block.spots[0].walk == 0);
    CHECK(ledge.walk_at(0) == std::vector<Record>{{150, 29, 0}});
    CHECK(block.spots[1].x == 165);
    CHECK(block.spots[1].walk == 8);
    CHECK(ledge.walk_at(8) == std::vector<Record>{{150, 29, 1}, {165, 29, 0}});

    // The places it walked, right from the start; the walk left from the
    // start finds the start already walked.
    const PathSearch& search = ledge.computer.run.search;
    CHECK(search.visited_count == 31);
    CHECK(search.visited.front() == PathPlace{150, 29});
    CHECK(search.visited[30] == PathPlace{180, 29});
    CHECK(search.depth == 0);
}

TEST_CASE("a wall stops the walk; 15 places back the worm jumps, and the places it lands at are walked", "[computer]") {
    Ledge ledge;
    ledge.world.solid(170, 0, 176, 30);
    CHECK(ledge.find_spots(150, 29) == 2);
    const ComputerBlock& block = ledge.computer.block;

    // Right to the wall, 150 to 169. Then from 155 (where the place at 154
    // stepped to): the jump right meets the wall, the backflip right lands
    // at 161, walked already; the jump left lands at 139, and the walk goes
    // left to 100, then the backflip left lands at 148, and its walk left
    // meets 139.
    CHECK(block.spot_count == 5);
    CHECK(block.search_word == 96);
    CHECK(block.spots[2].x == 128);
    CHECK(block.spots[2].walk == 20);
    CHECK(ledge.walk_at(20) == std::vector<Record>{{150, 29, 1}, {155, 29, -2}, {139, 29, -1}, {128, 29, 0}});
    CHECK(block.spots[3].x == 112);
    CHECK(block.spots[3].walk == 44);
    CHECK(ledge.walk_at(44) ==
          std::vector<Record>{{150, 29, 1}, {155, 29, -2}, {139, 29, -1}, {123, 29, -1}, {112, 29, 0}});
    CHECK(block.spots[4].x == 145);
    CHECK(block.spots[4].walk == 72);
    CHECK(ledge.walk_at(72) == std::vector<Record>{{150, 29, 1}, {155, 29, -3}, {148, 29, -1}, {145, 29, 0}});
    CHECK(ledge.computer.run.search.visited_count == 69);

    // The last walk's padding is what the longer one before it left in the
    // scratch: the end of the walk to 112.
    CHECK(block.path[92] == 112);
    CHECK(block.path[93] == 0);
    CHECK(block.path[94] == 29);
    CHECK(block.path[95] == 0);
}

namespace {

// A search's state as a search sets it up, its pauses far off, for running
// a walk or a jump by itself.
void set_up(Ledge& ledge) {
    PathSearch& search = ledge.computer.run.search;
    search.worm = ledge.world.worm_id(1, 1);
    search.climb = 8;
    search.countdown = 1000;
    search.deepest_drop = 21;
}

ObjectId add_mine(Ledge& ledge, std::int32_t x, std::int32_t y, std::int32_t dud = 0) {
    Mine mine{};
    mine.entity.block.x = Fixed::from_int(x);
    mine.entity.block.y = Fixed::from_int(y);
    mine.block.dud = dud;
    const ObjectId id = ledge.world.state.objects.add(ledge.world.root, std::move(mine));
    ledge.world.state.transient.mines.push_back(id);
    return id;
}

ObjectId add_fire(Ledge& ledge, std::int32_t x, std::int32_t y) {
    Fire fire{};
    fire.block.x = Fixed::from_int(x);
    fire.block.y = Fixed::from_int(y);
    const ObjectId id = ledge.world.state.objects.add(ledge.world.root, fire);
    ledge.world.state.transient.fires.push_back(id);
    return id;
}

}  // namespace

TEST_CASE("the second set of places goes after the first in the path, and keeps the path's word", "[computer]") {
    Ledge ledge;
    ComputerBlock& block = ledge.computer.block;
    block.search_word = 40;
    block.spot_count = 7;
    CHECK(ledge.find_spots(150, 29, 1) == 1);
    CHECK(ledge.found() == 1);
    CHECK(block.route_count == 2);
    CHECK(block.route[0].walk == 40);
    CHECK(block.route[1].x == 165);
    CHECK(block.route[1].walk == 48);
    CHECK(ledge.walk_at(48) == std::vector<Record>{{150, 29, 1}, {165, 29, 0}});
    CHECK(block.search_word == 40);
    CHECK(block.spot_count == 7);
}

TEST_CASE("no search from a worm that moves, is not standing still, or stands on nothing", "[computer]") {
    for (int test = 0; test < 3; ++test) {
        Ledge ledge;
        ComputerBlock& block = ledge.computer.block;
        block.search_word = 40;
        std::int32_t y = 29;
        if (test == 0) {
            ledge.worm.speed_x = Fixed::from_raw(1);
        } else if (test == 1) {
            ledge.worm.state = static_cast<std::int32_t>(WormState::WALKING);
        } else {
            y = 20;
        }

        CHECK(ledge.find_spots(150, y) == 0);
        CHECK(ledge.found() == 0);
        CHECK(block.spot_count == 0);
        CHECK(block.search_word == 0);
        CHECK(block.spots[0].x == 0);
    }

    // The other states it searches from.
    for (const WormState state : {WormState::AIMING, WormState::STUCK, WormState::IDLE_BLOCKED}) {
        Ledge ledge;
        ledge.worm.state = static_cast<std::int32_t>(state);
        static_cast<void>(ledge.find_spots(150, 29));
        CHECK(ledge.computer.block.spot_count == 2);
    }
}

TEST_CASE("a worm that cannot walk has only its start; one that moves while the search pauses ends it", "[computer]") {
    Ledge ledge;
    ComputerBlock& block = ledge.computer.block;
    block.worm_answer[16] = 0x10000;
    CHECK(ledge.find_spots(150, 29) == 0);
    CHECK(block.spot_count == 1);
    CHECK(block.search_word == 8);

    // The first walk pauses at once.
    Ledge moved;
    moved.computer.run.stack.frames.emplace_back(FindSpotsFrame{.x = 150 * PIXEL, .y = 29 * PIXEL});
    bool paused = false;
    moved.world.with_delivery([&](MatchDelivery& delivery) { paused = run_slice(moved.computer, delivery); });
    CHECK(paused);
    CHECK(moved.computer.run.search.countdown == 40);
    moved.worm.speed_y = Fixed::from_raw(1);
    moved.world.with_delivery([&](MatchDelivery& delivery) { paused = run_slice(moved.computer, delivery); });
    CHECK_FALSE(paused);
    CHECK(moved.found() == 0);
    CHECK(moved.computer.block.spot_count == 0);
    CHECK(moved.computer.block.search_word == 8);
    CHECK(moved.computer.run.search.abort == 1);
}

TEST_CASE("before logic version 90 the search walks every place again", "[computer]") {
    Ledge ledge;
    ledge.world.state.settings.logic_version = 89;
    static_cast<void>(ledge.find_spots(150, 29));
    // Right to the edge, then left from the start again to the other.
    CHECK(ledge.computer.run.search.visited_count == 31 + 51);
    CHECK(ledge.computer.block.spot_count == 6);
}

TEST_CASE("a walk stops where the danger from live mines and fires rises", "[computer]") {
    {
        Ledge ledge;
        add_mine(ledge, 190, 29);
        add_mine(ledge, 190, 29, 1);
        ledge.world.state.transient.mines.push_back(NO_OBJECT);
        // 16 at the start, 40 pixels off; 20 at 154, the fourth step.
        static_cast<void>(ledge.find_spots(150, 29));
        CHECK(ledge.computer.run.search.visited_count == 4);
    }
    {
        Ledge ledge;
        add_mine(ledge, 190, 29, 1);
        static_cast<void>(ledge.find_spots(150, 29));
        CHECK(ledge.computer.run.search.visited_count == 31);
    }
    {
        Ledge ledge;
        add_fire(ledge, 186, 29);
        ledge.world.state.transient.fires.push_back(NO_OBJECT);
        // None at the start, 36 pixels off; 4 at 154.
        static_cast<void>(ledge.find_spots(150, 29));
        CHECK(ledge.computer.run.search.visited_count == 4);
    }
}

TEST_CASE("off an edge the walk drops to ground within reach and walks on from there both ways", "[computer]") {
    Ledge ledge;
    ledge.world.solid(181, 40, 196, 100);
    static_cast<void>(ledge.find_spots(150, 29));
    const ComputerBlock& block = ledge.computer.block;
    // 150 to 180 on the ledge, 181 to 195 below.
    CHECK(ledge.computer.run.search.visited_count == 46);
    CHECK(block.spot_count == 3);
    CHECK(block.spots[2].x == 181);
    CHECK(block.spots[2].y == 39);
    CHECK(ledge.walk_at(block.spots[2].walk) ==
          std::vector<Record>{{150, 29, 1}, {166, 29, 1}, {181, 29, 4}, {181, 39, 0}});
}

TEST_CASE("a jump back from a wall below a shelf lands under the shelf and walks on", "[computer]") {
    // A shelf a pixel thick, the floor 20 pixels below it, and a wall 16
    // places past the shelf's end: from 181 the jump back clears the
    // shelf's edge and lands beneath it, where the shelf's own places have
    // the same x.
    Ledge ledge;
    ledge.world.state.landscape.mask = empty_mask(200, 100);
    ledge.world.solid(100, 30, 181, 31);
    ledge.world.solid(0, 50, 197, 100);
    ledge.world.solid(197, 0, 200, 100);
    static_cast<void>(ledge.find_spots(150, 29));
    const PathSearch& search = ledge.computer.run.search;
    const auto walked = [&](std::int16_t x, std::int16_t y) {
        const auto end = search.visited.begin() + search.visited_count;
        return std::ranges::find(search.visited.begin(), end, PathPlace{x, y}) != end;
    };
    CHECK(walked(180, 29));
    CHECK(walked(181, 49));
    CHECK(walked(196, 49));
    CHECK(walked(150, 49));
    CHECK(walked(120, 49));
}

TEST_CASE("before logic 90 the search walks where it has been, and drops where it has landed", "[computer]") {
    // The drop off the shelf's right end lands on the floor, and the walk
    // back from there goes under the shelf; then the start's walk left goes
    // along the shelf and drops off its left end onto the floor walked.
    Ledge ledge;
    ledge.world.state.landscape.mask = empty_mask(200, 100);
    ledge.world.state.settings.logic_version = 89;
    ledge.world.solid(100, 30, 181, 31);
    ledge.world.solid(0, 50, 200, 100);
    static_cast<void>(ledge.find_spots(150, 29));
    const PathSearch& search = ledge.computer.run.search;
    const auto end = search.visited.begin() + search.visited_count;
    CHECK(std::ranges::count(search.visited.begin(), end, PathPlace{99, 49}) == 1);
    CHECK(std::ranges::count(search.visited.begin(), end, PathPlace{100, 29}) == 1);
}

TEST_CASE("a jump that neither lands nor meets anything in 63 steps finds nothing", "[computer]") {
    // A sixteenth of a pixel a step: no jump falls a pixel a step before its
    // end, and those toward the wall meet it.
    Ledge ledge;
    ledge.world.solid(170, 0, 176, 30);
    ledge.world.state.world.water.gravity = PIXEL / 16;
    static_cast<void>(ledge.find_spots(150, 29));
    CHECK(ledge.computer.run.search.visited_count == 20);
    CHECK(ledge.computer.block.spot_count == 2);
}

TEST_CASE("a drop deeper than the gravity allows, or into danger, is not taken", "[computer]") {
    for (const std::int32_t gravity : {0, 8 * PIXEL, PIXEL / 2}) {
        Ledge ledge;
        ledge.world.solid(181, 40, 196, 100);
        ledge.world.state.world.water.gravity = gravity;
        static_cast<void>(ledge.find_spots(150, 29));
        // Half a pixel a step reaches 52 pixels; none and 8 reach none.
        CHECK(ledge.computer.run.search.visited_count == (gravity == PIXEL / 2 ? 46 : 31));
    }

    // A mine 51 pixels below the ledge: the drop gives up at y 38, its
    // ninth pixel.
    Ledge ledge;
    ledge.world.solid(181, 40, 196, 100);
    add_mine(ledge, 181, 90);
    static_cast<void>(ledge.find_spots(150, 29));
    CHECK(ledge.computer.run.search.visited_count == 31);
}

TEST_CASE("a walk that has nowhere to stand 15 places back tries no jumps", "[computer]") {
    Ledge ledge;
    ledge.worm.x = Fixed::from_int(100);
    ledge.world.solid(117, 0, 120, 30);
    static_cast<void>(ledge.find_spots(100, 29));
    CHECK(ledge.computer.run.search.visited_count == 17);
    CHECK(ledge.computer.block.spot_count == 2);
}

TEST_CASE("a walk takes no place once the search is over, full, near the water or in the air", "[computer]") {
    for (int test = 0; test < 7; ++test) {
        Ledge ledge;
        set_up(ledge);
        PathSearch& search = ledge.computer.run.search;
        std::int32_t y = 29;
        switch (test) {
        case 0:
            search.abort = 1;
            break;
        case 1:
            search.spot_count = 0x80;
            break;
        case 2:
            search.write_at = 0x2000;
            break;
        case 3:
            ledge.world.state.data.frame.water_level = 45;
            break;
        case 4:
            y = 20;
            break;
        case 5:
            search.visited_count = 0x1000;
            break;
        default:
            search.depth = 0x100;
            break;
        }

        static_cast<void>(ledge.run(PathWalkFrame{.x = 150 * PIXEL, .y = y * PIXEL, .direction = 1}));
        CAPTURE(test);
        CHECK(search.visited.front() == PathPlace{});
        CHECK(search.abort == (test == 0 || test == 4 ? 1 : 0));
    }

    // Just above the water's reach, it walks.
    Ledge ledge;
    set_up(ledge);
    ledge.world.state.data.frame.water_level = 46;
    static_cast<void>(ledge.run(PathWalkFrame{.x = 150 * PIXEL, .y = 29 * PIXEL, .direction = 1}));
    CHECK(ledge.computer.run.search.visited_count == 31);
}

TEST_CASE("a spot whose walk does not fit is not kept", "[computer]") {
    // A walk of more than 202 records does not fit in the scratch.
    Ledge ledge;
    set_up(ledge);
    PathSearch& search = ledge.computer.run.search;
    search.depth = 250;
    for (std::size_t at = 0; at < 250; ++at) {
        search.path[at] = {.x = 10, .y = 10, .move = static_cast<std::int16_t>(at % 2 == 0 ? 1 : -1)};
    }

    search.new_places = 15;
    static_cast<void>(ledge.run(PathWalkFrame{.x = 150 * PIXEL, .y = 29 * PIXEL, .direction = 1}));
    CHECK(search.spot_count == 0);
    CHECK(ledge.computer.block.spots[0].x == 150);
    CHECK(search.write_at == 0);

    // Past the path's end, and before its start.
    for (const std::int32_t word : {0x1FFC, -100}) {
        Ledge from;
        from.computer.block.search_word = word;
        static_cast<void>(from.find_spots(150, 29, 1));
        CAPTURE(word);
        CHECK(from.computer.block.route_count == 0);
        CHECK(from.computer.run.search.write_at == (word < 0 ? -80 : 0x2000));
        CHECK(from.computer.run.search.visited_count == (word < 0 ? 31 : 0));
    }
}

TEST_CASE("a drop from a full path stops there; before logic version 252 it overwrites the places", "[computer]") {
    const auto drop_at_depth = [](std::int32_t version, std::int32_t y) {
        auto ledge = std::make_unique<Ledge>();
        ledge->world.state.settings.logic_version = version;
        ledge->world.solid(170, y + 1, 181, y + 2);
        ledge->world.solid(181, y + 11, 190, 100);
        set_up(*ledge);
        ledge->computer.run.search.depth = 0xFF;
        static_cast<void>(ledge->run(PathWalkFrame{.x = 180 * PIXEL, .y = y * PIXEL, .direction = 1}));
        return ledge;
    };

    auto kept = drop_at_depth(252, 29);
    PathSearch& search = kept->computer.run.search;
    CHECK(search.visited_count == 1);
    CHECK(search.visited.front() == PathPlace{180, 29});
    CHECK(search.depth == 0xFF);
    CHECK(search.abort == 0);

    auto overwritten = drop_at_depth(251, 29);
    PathSearch& old = overwritten->computer.run.search;
    CHECK(old.visited_count == 0x1D00B5);
    CHECK(old.visited.front() == PathPlace{4, 29});
    CHECK(old.depth == 0xFF);
    CHECK(overwritten->world.state.data.random.game_state != GameState::FAULT);

    // At the top of the map the count is small: the match faults, and the
    // place stays on the path.
    auto faulted = drop_at_depth(251, 0);
    PathSearch& top = faulted->computer.run.search;
    CHECK(top.visited_count == 181);
    CHECK(top.abort == 1);
    CHECK(top.depth == 0x100);
    CHECK(faulted->world.state.data.random.game_state == GameState::FAULT);
}

namespace {

// Stairs from x 40 to 50, each column 2 pixels higher than the one to its
// right (column 45's top is at 40), and a floor from 60 to 80 at 40.
void build_stairs(Ledge& ledge) {
    for (std::int32_t step = 0; step <= 10; ++step) {
        ledge.world.solid(40 + step, 50 - (2 * step), 41 + step, 100);
    }

    ledge.world.solid(60, 40, 81, 100);
    set_up(ledge);
}

// A fall straight down from pixel (x, y).
PathJumpFrame fall_from(std::int32_t x, std::int32_t y) { return {.x = x, .y = y, .direction = 1, .gravity = PIXEL}; }

}  // namespace

TEST_CASE("a jump lands where it falls a pixel or more a step with ground 2 pixels below, and walks on", "[computer]") {
    Ledge ledge;
    build_stairs(ledge);
    PathSearch& search = ledge.computer.run.search;
    static_cast<void>(ledge.run(fall_from(70, 10)));
    // 70 to 80 walking right; walking left, 70 is walked already.
    CHECK(search.visited_count == 11);
    CHECK(search.visited.front() == PathPlace{70, 39});

    // Falling 8 pixels a step it does not land.
    Ledge fast;
    build_stairs(fast);
    static_cast<void>(fast.run(fall_from(45, 0)));
    CHECK(fast.computer.run.search.visited_count == 0);

    // On the stairs it lands at 39 on column 45, but cannot stand there: 3
    // pixels left the ground is 6 lower.
    Ledge stairs;
    build_stairs(stairs);
    static_cast<void>(stairs.run(fall_from(45, 10)));
    CHECK(stairs.computer.run.search.visited_count == 0);

    // Nor where the danger is more than the walk allowed.
    Ledge danger;
    build_stairs(danger);
    add_mine(danger, 70, 39);
    static_cast<void>(danger.run(fall_from(70, 10)));
    CHECK(danger.computer.run.search.visited_count == 0);
    PathJumpFrame allowed = fall_from(70, 10);
    allowed.penalty = 56;
    static_cast<void>(danger.run(allowed));
    CHECK(danger.computer.run.search.visited_count == 11);
}

TEST_CASE("a jump to a place walked ends; with the places full, one not walked faults the match", "[computer]") {
    for (const bool walked : {true, false}) {
        Ledge ledge;
        build_stairs(ledge);
        PathSearch& search = ledge.computer.run.search;
        search.visited_count = 0x1000;
        if (walked) {
            search.visited[0x0FFF] = {70, 39};
        }

        static_cast<void>(ledge.run(fall_from(70, 10)));
        CAPTURE(walked);
        CHECK(search.abort == (walked ? 0 : 1));
        CHECK((ledge.world.state.data.random.game_state == GameState::FAULT) == !walked);
    }

    Ledge ledge;
    build_stairs(ledge);
    PathSearch& search = ledge.computer.run.search;
    search.visited_count = 1;
    search.visited[0] = {70, 39};
    static_cast<void>(ledge.run(fall_from(70, 10)));
    CHECK(search.visited_count == 1);
}

TEST_CASE("a jump pauses on the search's 40th step; a worm moved meanwhile stops the walks after it", "[computer]") {
    Ledge ledge;
    build_stairs(ledge);
    PathSearch& search = ledge.computer.run.search;
    search.countdown = 1;
    ledge.computer.run.stack.frames.emplace_back(fall_from(70, 10));
    bool paused = false;
    ledge.world.with_delivery([&](MatchDelivery& delivery) { paused = run_slice(ledge.computer, delivery); });
    CHECK(paused);
    ledge.worm.speed_x = Fixed::from_raw(1);
    ledge.world.with_delivery([&](MatchDelivery& delivery) { paused = run_slice(ledge.computer, delivery); });
    CHECK_FALSE(paused);
    CHECK(search.abort == 1);
    CHECK(search.visited_count == 0);

    // Not moved, it goes on.
    Ledge still;
    build_stairs(still);
    still.computer.run.search.countdown = 1;
    CHECK(still.run(fall_from(70, 10)) == 1);
    CHECK(still.computer.run.search.visited_count == 11);
}
