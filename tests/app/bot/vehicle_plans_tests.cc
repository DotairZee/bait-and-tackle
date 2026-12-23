// SPDX-License-Identifier: GPL-3.0-or-later
// The bot and Bait & Tackle's vehicles, on the test match's worms set down on
// a flat field with one beside the worm whose turn it is: which one it may
// take, the plans each kind gives, how the hands drive one, and that a turn
// thought through with them plays as its rehearsal said.
#include <match/registry.hh>
#include <objects/vehicle.hh>

#include <wh/bot/arsenal.hh>
#include <wh/bot/choice.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/position.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/vehicle_plans.hh>
#include <wh/math/fixed.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/stream_keys.hh>
#include <wh/sim/state/vehicle.hh>
#include <wh/sim/state/worm.hh>
#include <wh/sim/vehicles.hh>

#include <support/test_world.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "bot_match.hh"

using namespace wh::bot;
using wh::math::Fixed;
using wh::sim::VehicleKind;

namespace {

constexpr std::int32_t MIDDLE = 700;
constexpr std::int32_t FIELD = 500;  // the land's top
constexpr std::int32_t ENEMY_OFF = 170;

// The test match with vehicles, its land made one flat field, the worm of the
// turn at MIDDLE, an enemy worm to its right and the others far off.
class Yard {
public:
    Yard() : match_({.bt = {.on = true, .vehicles = {.drop_percent = 1}}}) {
        state_ = std::make_unique<wh::sim::MatchState>(match_.live->state());
        wh::sim::CollisionMask& mask = state_->landscape.mask;
        std::ranges::fill(mask.rows, std::uint8_t{0});
        wh::sim::testing::fill(mask, 0, FIELD, mask.width, mask.height);
        std::int32_t others = 0;
        for (auto& node : state_->objects) {
            auto* const worm = std::get_if<wh::sim::Worm>(&node.kind);
            if (worm == nullptr) {
                continue;
            }

            const bool own = worm->block.team == turn().team && worm->block.slot == turn().worm;
            const bool foe = worm->block.team != turn().team && worm->block.slot == 1;
            put(worm->entity.block, own ? MIDDLE : foe ? MIDDLE + ENEMY_OFF : 100 + (60 * others++), FIELD - 9);
        }
    }

    [[nodiscard]] Turn turn() const { return match_.turn; }

    [[nodiscard]] wh::sim::MatchState& state() { return *state_; }

    [[nodiscard]] Moment moment() const {
        Moment moment = match_.live->moment();
        return {.state = *state_, .input = moment.input, .devices = moment.devices, .now_ms = moment.now_ms};
    }

    // One of `kind` with its middle at `x`.
    wh::sim::ObjectId park(VehicleKind kind, std::int32_t x = MIDDLE) {
        const wh::sim::ObjectId launcher =
            wh::sim::find_registered(state_->objects, 0, wh::sim::RegistryKind::LAUNCHER);
        return wh::sim::construct_vehicle(*state_, launcher, kind, Fixed::from_int(x), Fixed::from_int(FIELD - 90),
                                          false);
    }

private:
    static void put(wh::sim::EntityBlock& entity, std::int32_t x, std::int32_t y) {
        entity.x = Fixed::from_int(x);
        entity.y = Fixed::from_int(y);
    }

    testing::BotMatch match_;
    std::unique_ptr<wh::sim::MatchState> state_;
};

struct Played {
    std::unique_ptr<Rehearsal> rehearsal;
    Hands hands;
};

Played play(const Yard& yard, const Plan& plan, std::int32_t most = 1500) {
    Played played{.rehearsal = std::make_unique<Rehearsal>(yard.moment()), .hands = Hands(plan, yard.turn())};
    for (std::int32_t frame = 0; frame < most && !played.hands.done(); ++frame) {
        played.rehearsal->frame(played.hands);
    }

    return played;
}

const Plan CLIMB_IN{.steps = {tap(Key::E), wait(KEY_GAP)}, .words = "in"};

}  // namespace

TEST_CASE("a vehicle beside the worm is one to take, unless its own side sits in it or the match has none",
          "[vehicle plans]") {
    Yard yard;
    CHECK(vehicle_to_take(yard.state(), yard.turn()) == wh::sim::NO_OBJECT);
    CHECK(vehicle_ridden(yard.state(), yard.turn()) == nullptr);
    CHECK(vehicle_plans(yard.state(), yard.turn()).empty());
    const wh::sim::ObjectId id = yard.park(VehicleKind::TANK);
    CHECK(vehicle_to_take(yard.state(), yard.turn()) == id);
    CHECK(free_vehicles(yard.state()).size() == 1);

    auto& block = yard.state().objects.get<wh::sim::Vehicle>(id).block;
    block.team = static_cast<std::int32_t>(yard.turn().team);
    block.worm = 2;
    CHECK(vehicle_to_take(yard.state(), yard.turn()) == wh::sim::NO_OBJECT);
    CHECK(free_vehicles(yard.state()).empty());
    // An enemy worm is thrown out of it.
    block.team = yard.turn().team == 1 ? 2 : 1;
    CHECK(vehicle_to_take(yard.state(), yard.turn()) == id);
    block.team = 0;
    yard.state().setup.bt.vehicles = {};
    CHECK(vehicle_to_take(yard.state(), yard.turn()) == wh::sim::NO_OBJECT);
}

TEST_CASE("each kind gives plans that climb in and use it, and one of them hurts the enemy", "[vehicle plans]") {
    const auto kind = static_cast<VehicleKind>(GENERATE(range(0, static_cast<int>(wh::sim::VEHICLE_KINDS))));
    CAPTURE(std::to_underlying(kind));
    Yard yard;
    yard.park(kind);
    const std::vector<VehiclePlan> plans = vehicle_plans(yard.state(), yard.turn());
    REQUIRE_FALSE(plans.empty());
    const bool lobs = kind == VehicleKind::TANK || kind == VehicleKind::MORTAR;
    std::int32_t most = 0;
    for (const VehiclePlan& made : plans) {
        CHECK(made.weapon == wh::sim::weapon_of(kind));
        CHECK(made.use == (lobs ? Use::SHOT : Use::IN_PLACE));
        REQUIRE(made.plan.steps.size() > 2);
        CHECK(made.plan.steps.front().key == Key::E);
        CHECK(std::string_view(made.plan.words).starts_with("climb in, "));
        const Rehearsed done = rehearse(yard.moment(), made.plan, yard.turn());
        const std::size_t enemy = yard.turn().team == 1 ? 1 : 0;
        most = std::max(most, healths(yard.state()).at(enemy) - done.after.at(enemy));
    }

    CHECK(most > 0);
}

TEST_CASE("a worm already in a vehicle plans without climbing in, and the hands go on from its seat",
          "[vehicle plans]") {
    Yard yard;
    yard.park(VehicleKind::ROCKET_CAR);
    const Played in = play(yard, CLIMB_IN);
    const wh::sim::MatchState& state = in.rehearsal->state();
    REQUIRE(vehicle_ridden(state, yard.turn()) != nullptr);
    CHECK(free_vehicles(state).empty());
    const std::vector<VehiclePlan> plans = vehicle_plans(state, yard.turn());
    REQUIRE_FALSE(plans.empty());
    for (const VehiclePlan& made : plans) {
        CHECK(made.plan.steps.front().key != Key::E);
        CHECK(std::string_view(made.plan.words).starts_with("ram "));
    }
}

TEST_CASE("the hands drive a vehicle to a place, jump what is in its way and give up in the end", "[hands]") {
    Yard yard;
    yard.park(VehicleKind::ROCKET_CAR);
    const auto drive = [](std::int32_t x, std::int32_t frames, std::int32_t within) {
        return Step{.what = Do::DRIVE, .a = x, .b = FIELD, .frames = frames, .within = within};
    };
    const Played driven =
        play(yard, {.steps = {tap(Key::E), wait(KEY_GAP), drive(MIDDLE + 120, 400, 5)}, .words = "drive"});
    CHECK_FALSE(driven.hands.stopped());
    const wh::sim::Vehicle* const there = vehicle_ridden(driven.rehearsal->state(), yard.turn());
    REQUIRE(there != nullptr);
    CHECK(std::abs(there->entity.block.x.whole() - (MIDDLE + 120)) <= 8);
    CHECK(arrived(*there, {.x = MIDDLE + 120, .y = 0}, 8));

    // A wall too high to roll over but not to jump.
    wh::sim::testing::fill(yard.state().landscape.mask, MIDDLE + 150, FIELD - 25, MIDDLE + 160, FIELD);
    const Played over =
        play(yard, {.steps = {tap(Key::E), wait(KEY_GAP), drive(MIDDLE + 330, 600, 20)}, .words = "drive"});
    CHECK_FALSE(over.hands.stopped());

    // Too far for the frames it has, or with no vehicle: it stops.
    CHECK(play(yard, {.steps = {tap(Key::E), wait(KEY_GAP), drive(MIDDLE - 600, 30, 5)}, .words = "drive"})
              .hands.stopped());
    CHECK(play(yard, {.steps = {drive(MIDDLE + 100, 100, 5)}, .words = "drive"}).hands.stopped());
}

TEST_CASE("the hands fly the Helicopter to a place and keep it there", "[hands]") {
    Yard yard;
    yard.park(VehicleKind::HELICOPTER);
    const Place over{.x = MIDDLE + 150, .y = FIELD - 200};
    const Step fly{.what = Do::DRIVE, .a = over.x, .b = over.y, .frames = 450, .within = 20};
    Step stay = fly;
    stay.frames = 60;
    stay.within = 0;
    const Played flown = play(yard, {.steps = {tap(Key::E), wait(KEY_GAP), fly, stay}, .words = "fly"});
    CHECK_FALSE(flown.hands.stopped());
    const wh::sim::Vehicle* const there = vehicle_ridden(flown.rehearsal->state(), yard.turn());
    REQUIRE(there != nullptr);
    CHECK(std::abs(there->entity.block.x.whole() - over.x) <= 60);
    CHECK(std::abs(there->entity.block.y.whole() - over.y) <= 60);
}

TEST_CASE("the aim keys turn a vehicle's gun to the angle asked for", "[hands]") {
    Yard yard;
    yard.park(VehicleKind::MORTAR);
    constexpr std::int32_t ANGLE = AIM_LEVEL + (50 * AIM_DEGREE);
    const Played aimed = play(yard, {.steps = {tap(Key::E), wait(KEY_GAP), face(-1), aim(ANGLE)}, .words = "aim"});
    CHECK_FALSE(aimed.hands.stopped());
    const wh::sim::Vehicle* const gun = vehicle_ridden(aimed.rehearsal->state(), yard.turn());
    REQUIRE(gun != nullptr);
    CHECK(gun->block.facing == -1);
    CHECK(std::abs(gun->block.aim - ANGLE) <= 2 * 0x2C0);
}

TEST_CASE("a worm in a vehicle is less exposed, one at a gun as much as ever", "[position]") {
    const auto exposed = [](VehicleKind kind, bool in) {
        Yard yard;
        yard.park(kind);
        const Played played = play(yard, in ? CLIMB_IN : Plan{.steps = {wait(KEY_GAP)}, .words = "stay"});
        return exposure_value(played.rehearsal->state(), yard.turn());
    };
    CHECK(exposed(VehicleKind::MECH, false) < 0);
    CHECK(exposed(VehicleKind::MECH, true) > exposed(VehicleKind::MECH, false));
    CHECK(exposed(VehicleKind::SNIPER_RIFLE, true) == exposed(VehicleKind::SNIPER_RIFLE, false));
}

TEST_CASE("a turn thought through beside a vehicle plays as its rehearsal said, in it or out of it",
          "[arsenal][vehicle plans]") {
    const bool seated = GENERATE(false, true);
    CAPTURE(seated);
    Yard yard;
    yard.park(VehicleKind::MACHINE_GUN);
    const Played in = play(yard, seated ? CLIMB_IN : Plan{.steps = {wait(KEY_GAP)}, .words = "stay"});
    const Moment from = in.rehearsal->moment();
    ThinkOptions options;
    options.most_frames = 60'000;
    const Thought thought = think(from, yard.turn(), options);
    REQUIRE_FALSE(thought.plan.steps.empty());
    const Rehearsed again = rehearse(from, thought.plan, yard.turn());
    CHECK(again.checksum == thought.checksum);
    CHECK(again.after == thought.after);

    // Told to leave them alone it never touches one.
    options.vehicles = false;
    const Thought on_foot = think(from, yard.turn(), options);
    CHECK(std::ranges::none_of(on_foot.plan.steps, [](const Step& step) { return step.key == Key::E; }));
}
