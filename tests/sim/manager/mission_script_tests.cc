// SPDX-License-Identifier: GPL-3.0-or-later
// A mission's script (manager/mission_script.cc): the event queue's entries
// by the turn, the setup queue's steps and waits, and what each code places,
// sends or sets.
#include <manager/mission_script.hh>
#include <objects/crate.hh>

#include <wh/math/random.hh>
#include <wh/sim/events/line_queued.hh>
#include <wh/sim/messages/earthquake.hh>
#include <wh/sim/messages/flash.hh>
#include <wh/sim/messages/rain.hh>
#include <wh/sim/messages/water_rise.hh>
#include <wh/sim/state/mission_script.hh>

#include <support/match_checks.hh>
#include <support/test_world.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

using namespace wh::sim;
using wh::math::Fixed;
using wh::sim::testing::noted;
using wh::sim::testing::put_word;
using wh::sim::testing::TestWorld;

namespace {

// Two teams on the 64 pixel square map, with the launcher the placed things
// go under, eight free handles and room for eight mines, the water at 60.
struct Script : TestWorld {
    Script() : TestWorld({1, 1}) {
        EventListener listener{};
        listener.keys = {.first = 0, .second = 25};
        state.objects.add(root, listener);

        for (std::uint32_t slot = 0; slot < 8; ++slot) {
            state.data.handles.free_slots[slot] = slot + 1;
        }

        state.data.handles.free_slot_count = 8;
        state.settings.max_mines = 8;
        state.transient.mines.assign(8, NO_OBJECT);
        state.setup.shapes[5] = testing::solid_shape(1, 1);
        state.setup.shapes[2] = testing::solid_shape(1, 1);
        state.settings.logic_version = 500;
        state.data.frame.water_level = 60;
    }

    ManagerTurnBlock& turn() { return manager().turn; }

    void event(std::int32_t at, ScriptCode code, const ScriptPayload& payload = {}) {
        state.setup.mission_events.push_back(MissionEvent{.turn = at, .code = code, .payload = payload});
        state.settings.event_queue_count = static_cast<std::uint16_t>(state.setup.mission_events.size());
    }

    void step(ScriptCode code, const ScriptPayload& payload = {}) {
        state.setup.mission_steps.push_back(MissionStep{.code = code, .payload = payload});
        state.settings.setup_queue_count = static_cast<std::uint16_t>(state.setup.mission_steps.size());
    }

    bool event_step() {
        bool ran = false;
        call(root, [&](auto& object, MatchDelivery& delivery) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Manager>) {
                ran = run_event_step(object, delivery);
            }
        });
        return ran;
    }

    std::int32_t setup_queue() {
        std::int32_t run = 0;
        call(root, [&](auto& object, MatchDelivery& delivery) {
            if constexpr (std::is_same_v<std::remove_cvref_t<decltype(object)>, Manager>) {
                run = run_setup_queue(object, delivery);
            }
        });
        return run;
    }

    // The crates on the map, in the order they came.
    std::vector<const Crate*> crates() const {
        std::vector<const Crate*> found;
        for (const auto& node : state.objects) {
            if (const auto* crate = std::get_if<Crate>(&node.kind); crate != nullptr && !node.removed) {
                found.push_back(crate);
            }
        }

        return found;
    }

    template <typename T>
    std::size_t count_of() const {
        std::size_t count = 0;
        for (const auto& node : state.objects) {
            count += !node.removed && std::holds_alternative<T>(node.kind) ? 1U : 0U;
        }

        return count;
    }
};

template <typename T>
ScriptPayload payload_of(const T& layout) {
    const auto bytes = std::bit_cast<std::array<std::uint8_t, sizeof(T)>>(layout);
    ScriptPayload payload{};
    for (std::size_t index = 0; index < bytes.size(); ++index) {
        payload.at(index) = bytes.at(index);
    }

    return payload;
}

ScriptPayload text_of(std::string_view text) {
    ScriptPayload payload{};
    for (std::size_t index = 0; index < text.size(); ++index) {
        payload.at(index) = static_cast<std::uint8_t>(text[index]);
    }

    return payload;
}

}  // namespace

TEST_CASE("the event queue passes over past entries, runs this turn's and waits for later ones", "[mission script]") {
    Script script;
    script.event(0, ScriptCode::SET_FLAG);
    script.event(2, ScriptCode::CLEAR_FLAG);
    script.event(3, ScriptCode::SET_FLAG);
    script.turn().turn_number = 2;
    script.turn().setup_queue_blocked = 1;
    CHECK(script.event_step());
    CHECK(script.turn().event_queue_index == 2);
    CHECK(script.turn().setup_queue_blocked == 0u);
    CHECK_FALSE(script.event_step());
    CHECK(script.turn().event_queue_index == 2);

    // The flag is set for its turn; past the last entry nothing runs.
    script.turn().turn_number = 3;
    CHECK(script.event_step());
    CHECK(script.turn().setup_queue_blocked == 1u);
    CHECK_FALSE(script.event_step());

    // Every entry past: the queue runs out.
    Script past;
    past.event(0, ScriptCode::SET_FLAG);
    past.turn().turn_number = 1;
    CHECK_FALSE(past.event_step());
    CHECK(past.turn().event_queue_index == 1);
}

TEST_CASE("a jump starts the event queue again at the turn before the one named", "[mission script]") {
    Script script;
    script.event(0, ScriptCode::JUMP_TO_TURN, payload_of(ScriptTurn{.turn = 5}));
    CHECK(script.event_step());
    CHECK(script.turn().event_queue_index == 0);
    CHECK(script.turn().turn_number == 4);
}

TEST_CASE("an entry that cannot run waits, and nothing runs once the round is decided", "[mission script]") {
    Script unknown;
    unknown.event(0, ScriptCode::WAIT_FOR_CRATES);
    CHECK_FALSE(unknown.event_step());
    CHECK(unknown.turn().event_queue_index == 0);

    Script decided;
    decided.event(0, ScriptCode::SET_FLAG);
    decided.state.data.random.game_state = GameState::OVER;
    CHECK_FALSE(decided.event_step());
    CHECK(decided.turn().setup_queue_blocked == 0u);

    Script ended;
    ended.event(0, ScriptCode::END_ROUND);
    ended.event(0, ScriptCode::SET_FLAG);
    CHECK(ended.event_step());
    CHECK(ended.state.data.random.game_state == GameState::ENDED_BY_SCRIPT);
    CHECK_FALSE(ended.event_step());
}

TEST_CASE("a count past the mission's records is reported", "[mission script]") {
    Script events;
    events.event(1, ScriptCode::SET_FLAG);
    events.state.settings.event_queue_count = 2;
    events.turn().event_queue_index = 1;
    CHECK_FALSE(events.event_step());
    CHECK(noted(events.state, "an event past the mission's records"));

    Script steps;
    steps.step(ScriptCode::CLEAR_FLAG);
    steps.state.settings.setup_queue_count = 2;
    steps.turn().setup_queue_index = 1;
    CHECK(steps.setup_queue() == 0);
    CHECK(noted(steps.state, "a setup step past the mission's records"));
}

TEST_CASE("the nuclear test, the earthquake, the rain and sudden death are sent to the manager", "[mission script]") {
    Script script;
    WeaponDef& nuclear = weapon_def(script.state.setup, Weapon::NUCLEAR_BOMB);
    put_word(nuclear, 0x38, 30);
    put_word(nuclear, 0x3C, 7);
    script.event(0, ScriptCode::NUCLEAR_TEST);
    script.event(0, ScriptCode::EARTHQUAKE);
    script.event(0, ScriptCode::RAIN);
    script.event(0, ScriptCode::SUDDEN_DEATH);

    for (int entry = 0; entry < 4; ++entry) {
        CHECK(script.event_step());
    }

    CHECK(script.events.told<WaterRise>() == std::vector{WaterRise{.pixels = 30, .seconds = 8}});
    CHECK(std::ranges::contains(script.events.told<Flash>(), Flash{.seconds = 8}));
    CHECK(script.worm(1, 1).block.poison == 7u);
    CHECK(script.worm(1, 1).block.poisoned_by == 8u);
    CHECK(std::ranges::contains(script.events.told<Earthquake>(), Earthquake{.seconds = 8, .active_team = 0}));
    CHECK(std::ranges::contains(script.events.told<Rain>(),
                                Rain{.count = 100, .interval_ms = 166, .weapon = Weapon::ARMAGEDDON, .parameter = 0}));
    CHECK(script.state.transient.camera_focus.set.used == 1);

    // Before logic version 168 the poison is the second kind.
    Script early;
    early.state.settings.logic_version = 167;
    early.event(0, ScriptCode::NUCLEAR_TEST);
    CHECK(early.event_step());
    CHECK(early.worm(1, 1).block.poisoned_by == 2u);
}

TEST_CASE("a mission's text joins the message board with its own words", "[mission script]") {
    Script script;
    script.event(0, ScriptCode::SHOW_TEXT, text_of("Destroy the target"));
    CHECK(script.event_step());
    const auto lines = script.events.told<LineQueued>();
    REQUIRE(lines.size() == 1);
    CHECK(lines.front().line.kind == -23);
    CHECK(lines.front().text.kind == LineTextKind::SCRIPT_TEXT);
    CHECK(lines.front().text.id == 0);
    CHECK(lines.front().text.number == 0);
    const auto& words = lines.front().script_text;
    CHECK(std::string_view(reinterpret_cast<const char*>(words.data())) == "Destroy the target");

    // A step's text, a line of another kind or an entry the match lacks has no
    // words.
    script.step(ScriptCode::SHOW_TEXT, text_of("Well done"));
    CHECK(script.setup_queue() == 1);
    const auto step_words = script_text_of(script.state, script.events.told<LineQueued>().back().text);
    CHECK(std::string_view(reinterpret_cast<const char*>(step_words.data())) == "Well done");
    CHECK(script_text_of(script.state, LineText{.kind = LineTextKind::STRING}) == std::array<std::uint8_t, 128>{});
    CHECK(script_text_of(script.state, LineText{.kind = LineTextKind::SCRIPT_TEXT, .id = 9}) ==
          std::array<std::uint8_t, 128>{});
    CHECK(script_text_of(script.state, LineText{.kind = LineTextKind::SCRIPT_TEXT, .id = -1}) ==
          std::array<std::uint8_t, 128>{});
    CHECK(script_text_of(script.state, LineText{.kind = LineTextKind::SCRIPT_TEXT, .id = 9, .number = 1}) ==
          std::array<std::uint8_t, 128>{});
}

TEST_CASE("crates and targets are placed where the script says, marked and vital as it says", "[mission script]") {
    Script script;
    script.solid(0, 40, 64, 64);
    script.event(0, ScriptCode::PLACE_WEAPON_CRATE,
                 payload_of(ScriptWeaponCrate{.bonus_points = 5,
                                              .bonus_turn_extension = 10,
                                              .x = 10,
                                              .y = 5,
                                              .weapon = Weapon::BAZOOKA,
                                              .ammo = 3,
                                              .on_ground = 0,
                                              .marked = 1,
                                              .vital = 1}));
    script.event(0, ScriptCode::PLACE_HEALTH_CRATE,
                 payload_of(ScriptHealthCrate{.bonus_points = 0,
                                              .bonus_turn_extension = 0,
                                              .x = 20,
                                              .y = 5,
                                              .health = 25,
                                              .on_ground = 1,
                                              .marked = 0,
                                              .vital = 0}));
    script.event(0, ScriptCode::PLACE_TARGET,
                 payload_of(ScriptTarget{.bonus_points = 0,
                                         .bonus_turn_extension = 0,
                                         .x = 30,
                                         .y = 5,
                                         .target_type = 1,
                                         .fall_speed = 50,
                                         .fuse_seconds = 0,
                                         .on_ground = 0,
                                         .marked = 1,
                                         .vital = 0}));
    script.event(0, ScriptCode::PLACE_TARGET,
                 payload_of(ScriptTarget{.bonus_points = 0,
                                         .bonus_turn_extension = 0,
                                         .x = 40,
                                         .y = 5,
                                         .target_type = 0,
                                         .fall_speed = 0,
                                         .fuse_seconds = 0,
                                         .on_ground = 1,
                                         .marked = 0,
                                         .vital = 0}));

    // A weapon crate set on the ground, a health crate dropped.
    script.event(0, ScriptCode::PLACE_WEAPON_CRATE,
                 payload_of(ScriptWeaponCrate{.bonus_points = 0,
                                              .bonus_turn_extension = 0,
                                              .x = 50,
                                              .y = 5,
                                              .weapon = Weapon::GRENADE,
                                              .ammo = 1,
                                              .on_ground = 1,
                                              .marked = 0,
                                              .vital = 0}));
    script.event(0, ScriptCode::PLACE_HEALTH_CRATE,
                 payload_of(ScriptHealthCrate{.bonus_points = 0,
                                              .bonus_turn_extension = 0,
                                              .x = 55,
                                              .y = 5,
                                              .health = 10,
                                              .on_ground = 0,
                                              .marked = 0,
                                              .vital = 0}));

    for (int entry = 0; entry < 6; ++entry) {
        CHECK(script.event_step());
    }

    const auto crates = script.crates();
    REQUIRE(crates.size() == 6);
    CHECK(crates[4]->entity.block.y == Fixed::from_int(39));
    CHECK(static_cast<CrateState>(crates[5]->entity.block.state) == CrateState::DROPPING);
    const CrateContents& weapon = crates[0]->block.contents;
    CHECK(weapon.kind == CrateKind::WEAPON);
    CHECK(weapon.weapon == Weapon::BAZOOKA);
    CHECK(weapon.amount == 3);
    CHECK(weapon.several_dropped == 5u);
    CHECK(weapon.seconds == 10u);
    CHECK(weapon.ends_match == 1);
    CHECK(static_cast<CrateState>(crates[0]->entity.block.state) == CrateState::DROPPING);
    CHECK(crates[1]->block.contents.health == 25);
    CHECK(crates[1]->entity.block.y == Fixed::from_int(39));
    CHECK(crates[2]->block.contents.kind == CrateKind::TIMED);
    CHECK(crates[2]->block.contents.fall_speed == 50);
    CHECK(static_cast<CrateState>(crates[2]->entity.block.state) == CrateState::PARACHUTE);
    CHECK(static_cast<CrateState>(crates[3]->entity.block.state) == CrateState::FALLING);
    CHECK(script.state.transient.marked_crates == 1);
    CHECK(script.state.transient.marked_targets == 1);
}

TEST_CASE("a crate whose place the match picks waits while no place is found", "[mission script]") {
    for (const ScriptCode code :
         {ScriptCode::PLACE_WEAPON_CRATE, ScriptCode::PLACE_HEALTH_CRATE, ScriptCode::PLACE_TARGET}) {
        Script full;
        full.solid(0, 0, 64, 64);
        // The x is at the same place in each code's payload.
        full.event(0, code,
                   payload_of(ScriptHealthCrate{.bonus_points = 0,
                                                .bonus_turn_extension = 0,
                                                .x = -1,
                                                .y = 0,
                                                .health = 0,
                                                .on_ground = 0,
                                                .marked = 0,
                                                .vital = 0}));
        CHECK_FALSE(full.event_step());
        CHECK(full.turn().event_queue_index == 0);
        CHECK(full.crates().empty());
    }
}

TEST_CASE("mines and oil drums are placed, drawing a fuse when the scheme leaves it to chance", "[mission script]") {
    Script script;
    script.state.settings.placed_mine_fuse = 2;
    script.event(0, ScriptCode::PLACE_MINE, payload_of(ScriptObject{.x = 10, .y = 20, .on_ground = 0}));
    script.event(0, ScriptCode::PLACE_DRUM, payload_of(ScriptObject{.x = 30, .y = 20, .on_ground = 0}));
    const std::uint32_t before = script.state.data.random.match_random;
    CHECK(script.event_step());
    CHECK(script.event_step());
    CHECK(script.count_of<Mine>() == 1);
    CHECK(script.count_of<OilDrum>() == 1);
    CHECK(script.state.data.random.match_random == before);

    // Each draws, the drum as well.
    Script drawn;
    drawn.state.settings.placed_mine_fuse = -1;
    drawn.event(0, ScriptCode::PLACE_MINE, payload_of(ScriptObject{.x = 10, .y = 20, .on_ground = 0}));
    drawn.event(0, ScriptCode::PLACE_DRUM, payload_of(ScriptObject{.x = 30, .y = 20, .on_ground = 0}));
    const std::uint32_t start = drawn.state.data.random.match_random;
    CHECK(drawn.event_step());
    const std::uint32_t after_mine = drawn.state.data.random.match_random;
    CHECK(after_mine != start);
    CHECK(drawn.event_step());
    CHECK(drawn.state.data.random.match_random != after_mine);
}

TEST_CASE("the setup queue runs its steps until one waits", "[mission script]") {
    Script script;
    script.step(ScriptCode::CLEAR_FLAG);
    script.step(ScriptCode::WAIT_FOR_TURN, payload_of(ScriptTurn{.turn = 2}));
    script.step(ScriptCode::WAIT_FOR_CRATES);
    script.step(ScriptCode::WAIT_FOR_TARGETS);
    script.step(ScriptCode::RESTART_SEQUENCE);

    // CLEAR_FLAG is the event queue's: the first step waits for ever.
    CHECK(script.setup_queue() == 0);
    script.state.setup.mission_steps[0].code = ScriptCode::WAIT_FOR_TURN;
    script.turn().turn_number = 1;
    CHECK(script.setup_queue() == 1);
    CHECK(script.turn().setup_queue_index == 1);
    script.turn().turn_number = 2;
    script.state.transient.marked_crates = 1;
    CHECK(script.setup_queue() == 1);
    CHECK(script.turn().setup_queue_index == 2);
    script.state.transient.marked_crates = 0;
    script.state.transient.marked_targets = 1;
    CHECK(script.setup_queue() == 1);
    script.state.transient.marked_targets = 0;
    // The targets' wait, the restart, and the queue again until the crates'
    // wait.
    script.state.transient.marked_crates = 1;
    CHECK(script.setup_queue() == 4);
    CHECK(script.turn().setup_queue_index == 2);
}

TEST_CASE("the setup queue waits while the flag is set, a call is pending or the round is decided",
          "[mission script]") {
    for (const int stop : {0, 1, 2}) {
        Script script;
        script.step(ScriptCode::WAIT_FOR_CRATES);
        if (stop == 0) {
            script.turn().setup_queue_blocked = 1;
        } else if (stop == 1) {
            script.turn().setup_queue_call_pending = 1;
        } else {
            script.state.data.random.game_state = GameState::OVER;
        }

        CHECK(script.setup_queue() == 0);
        CHECK(script.turn().setup_queue_index == 0);
    }
}
