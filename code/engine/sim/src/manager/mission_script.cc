// SPDX-License-Identifier: GPL-3.0-or-later
#include <manager/mission_script.hh>

#include <manager/lines.hh>
#include <manager/manager_sound.hh>
#include <match/camera.hh>
#include <match/draws.hh>
#include <match/registry.hh>
#include <match/send.hh>
#include <objects/crate.hh>
#include <objects/drop_point.hh>
#include <objects/mine.hh>
#include <objects/oil_drum.hh>
#include <weapons/weapon_settings.hh>

#include <wh/math/fixed.hh>
#include <wh/sim/messages/earthquake.hh>
#include <wh/sim/messages/flash.hh>
#include <wh/sim/messages/poisoned.hh>
#include <wh/sim/messages/rain.hh>
#include <wh/sim/messages/signal.hh>
#include <wh/sim/messages/water_rise.hh>
#include <wh/sim/state/mission_script.hh>

#include <cstddef>
#include <optional>

namespace wh::sim {

namespace {

using math::Fixed;

// The script's lines are the match's, held three times as long.
constexpr std::int32_t SCRIPT_LINE = -MATCH_LINE;
constexpr std::int32_t NUCLEAR_TEST_SECONDS = 8;
constexpr std::int32_t NUCLEAR_TEST_SOUND_PRIORITY = 8;
// The script's poison is poisoner bit 2 or, by the rules that make sudden
// death's bit 4, bit 8.
constexpr std::int32_t SCRIPT_POISON_BIT = 2;
constexpr std::int32_t LATER_SCRIPT_POISON_BIT = 8;
constexpr Earthquake SCRIPT_EARTHQUAKE{.seconds = 8, .active_team = 0};
// The Armageddon's meteors: 100 of them, one every 166 milliseconds.
constexpr Rain SCRIPT_RAIN{.count = 100, .interval_ms = 166, .weapon = Weapon::ARMAGEDDON, .parameter = 0};
// A placed mine's fuse when the scheme draws one: up to three seconds.
constexpr std::uint32_t DRAWN_FUSE_MS = 3000;
constexpr std::int32_t MS_A_SECOND = 1000;

// Where a crate of the script goes: its place, or with an x below 0 one the
// match picks, as for a crate it drops (none found: the entry waits).
std::optional<DropPoint> crate_place(MatchState& match, std::int16_t x, std::int16_t y) {
    if (x < 0) {
        return find_drop_point(match, true, true);
    }

    return DropPoint{.x = Fixed::from_int(x), .y = Fixed::from_int(y)};
}

// A mine or an oil drum at its place, under the launcher. Both draw a placed
// mine's fuse first when the scheme leaves it to chance.
void place_object(MatchDelivery& delivery, ScriptCode code, const ScriptPayload& payload) {
    MatchState& match = delivery.context();
    const auto object = script_payload<ScriptObject>(payload);
    std::int32_t fuse_ms = match.settings.placed_mine_fuse * MS_A_SECOND;
    if (match.settings.placed_mine_fuse < 0) {
        fuse_ms = static_cast<std::int32_t>(draw_match_random(match) % DRAWN_FUSE_MS);
    }

    const ObjectId owner = find_registered(match.objects, 0, RegistryKind::LAUNCHER);
    const Fixed x = Fixed::from_int(object.x);
    const Fixed y = Fixed::from_int(object.y);
    if (code == ScriptCode::PLACE_MINE) {
        MineSettings mine = PLACED_MINE;
        mine.fuse_ms = fuse_ms;
        construct_mine(delivery, owner, mine, MineLaunch{.team = 0, .worm = 0, .x = x, .y = y}, object.on_ground != 0,
                       true);
    } else {
        construct_oil_drum(match, owner, x, y, object.on_ground != 0);
    }
}

bool place_weapon_crate(MatchDelivery& delivery, const ScriptPayload& payload) {
    const auto crate = script_payload<ScriptWeaponCrate>(payload);
    const std::optional<DropPoint> point = crate_place(delivery.context(), crate.x, crate.y);
    if (!point) {
        return false;
    }

    // The bonus is the manager's when the crate is taken.
    CrateContents contents{};
    contents.drop_x = point->x;
    contents.drop_y = point->y;
    contents.several_dropped = static_cast<std::uint32_t>(crate.bonus_points);
    contents.seconds = static_cast<std::uint32_t>(crate.bonus_turn_extension);
    contents.kind = CrateKind::WEAPON;
    contents.amount = crate.ammo;
    contents.weapon = crate.weapon;
    contents.counted = crate.marked;
    contents.ends_match = crate.vital;
    spawn_crate(delivery, contents, crate.on_ground == 0 ? CrateEntry::DROPPED : CrateEntry::PLACED);
    return true;
}

bool place_health_crate(MatchDelivery& delivery, const ScriptPayload& payload) {
    const auto crate = script_payload<ScriptHealthCrate>(payload);
    const std::optional<DropPoint> point = crate_place(delivery.context(), crate.x, crate.y);
    if (!point) {
        return false;
    }

    CrateContents contents{};
    contents.drop_x = point->x;
    contents.drop_y = point->y;
    contents.several_dropped = static_cast<std::uint32_t>(crate.bonus_points);
    contents.seconds = static_cast<std::uint32_t>(crate.bonus_turn_extension);
    contents.kind = CrateKind::HEALTH;
    contents.health = crate.health;
    contents.counted = crate.marked;
    contents.ends_match = crate.vital;
    spawn_crate(delivery, contents, crate.on_ground == 0 ? CrateEntry::DROPPED : CrateEntry::PLACED);
    return true;
}

// A target comes down on its parachute, or stands on the ground.
bool place_target(MatchDelivery& delivery, const ScriptPayload& payload) {
    const auto target = script_payload<ScriptTarget>(payload);
    const std::optional<DropPoint> point = crate_place(delivery.context(), target.x, target.y);
    if (!point) {
        return false;
    }

    CrateContents contents{};
    contents.drop_x = point->x;
    contents.drop_y = point->y;
    contents.several_dropped = static_cast<std::uint32_t>(target.bonus_points);
    contents.seconds = static_cast<std::uint32_t>(target.bonus_turn_extension);
    contents.kind = CrateKind::TIMED;
    contents.target = target.target_type;
    contents.fall_speed = target.fall_speed;
    contents.fuse_seconds = target.fuse_seconds;
    contents.counted = target.marked;
    contents.ends_match = target.vital;
    spawn_crate(delivery, contents, target.on_ground != 0 ? CrateEntry::PLACED : CrateEntry::PARACHUTE);
    return true;
}

// What both queues do: true when the code is theirs and it ran.
bool run_shared(MatchDelivery& delivery, ScriptCode code, const ScriptPayload& payload, std::int32_t queue,
                std::size_t index) {
    MatchState& match = delivery.context();
    switch (code) {
    case ScriptCode::PLACE_MINE:
    case ScriptCode::PLACE_DRUM:
        place_object(delivery, code, payload);
        return true;
    case ScriptCode::PLACE_WEAPON_CRATE:
        return place_weapon_crate(delivery, payload);
    case ScriptCode::PLACE_HEALTH_CRATE:
        return place_health_crate(delivery, payload);
    case ScriptCode::PLACE_TARGET:
        return place_target(delivery, payload);
    case ScriptCode::END_ROUND:
        match.data.random.game_state = GameState::ENDED_BY_SCRIPT;
        return true;
    case ScriptCode::SHOW_TEXT:
        say(delivery, SCRIPT_LINE, 0,
            LineText{.kind = LineTextKind::SCRIPT_TEXT, .id = static_cast<std::int32_t>(index), .number = queue});
        return true;
    default:
        return false;
    }
}

// The Indian Nuclear Test's effects, by the weapon's own settings: the water
// rises, the screen flashes, its sound plays and every worm is poisoned.
void nuclear_test(MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    const auto nuclear = weapon_settings<NuclearTestSettings>(weapon_def(match.setup, Weapon::NUCLEAR_BOMB));
    send_registered(delivery, 0, RegistryKind::MANAGER,
                    WaterRise{.pixels = nuclear.water_rise, .seconds = NUCLEAR_TEST_SECONDS});
    send_registered(delivery, 0, RegistryKind::MANAGER, Flash{.seconds = NUCLEAR_TEST_SECONDS});
    queue_screen_sound(delivery, ids::EffectSample::INDIAN_ANTHEM, NUCLEAR_TEST_SOUND_PRIORITY);
    std::int32_t bit = SCRIPT_POISON_BIT;
    if (match.settings.rules().nuclear_poison_bit_4()) {
        bit = LATER_SCRIPT_POISON_BIT;
    }

    send_registered(delivery, 0, RegistryKind::MANAGER,
                    Poisoned{.amount = nuclear.poison, .bit = bit, .source_team = 0});
}

// The event queue's own codes, after the shared ones.
bool run_event(Manager& manager, MatchDelivery& delivery, const MissionEvent& event, std::size_t index) {
    if (run_shared(delivery, event.code, event.payload, 0, index)) {
        return true;
    }

    MatchState& match = delivery.context();
    ManagerTurnBlock& turn = manager.turn;
    switch (event.code) {
    case ScriptCode::NUCLEAR_TEST:
        nuclear_test(delivery);
        return true;
    case ScriptCode::EARTHQUAKE:
        send_registered(delivery, 0, RegistryKind::MANAGER, SCRIPT_EARTHQUAKE);
        return true;
    case ScriptCode::RAIN:
        // The camera looks at the map's middle.
        send_registered(delivery, 0, RegistryKind::MANAGER, SCRIPT_RAIN);
        set_focus(match, half_of_pixels(match.setup.map_width), half_of_pixels(match.setup.map_height));
        return true;
    case ScriptCode::SUDDEN_DEATH:
        send_registered(delivery, 0, RegistryKind::MANAGER, SuddenDeath{});
        return true;
    case ScriptCode::SET_FLAG:
        turn.setup_queue_blocked = 1;
        return true;
    case ScriptCode::CLEAR_FLAG:
        turn.setup_queue_blocked = 0;
        return true;
    case ScriptCode::JUMP_TO_TURN:
        // The queue starts again from its first entry, at the turn before
        // the one named.
        turn.event_queue_index = -1;
        turn.turn_number = script_payload<ScriptTurn>(event.payload).turn - 1;
        return true;
    default:
        return false;
    }
}

// The setup queue's own codes, after the shared ones: true when the step is
// done.
bool run_step(Manager& manager, MatchDelivery& delivery, const MissionStep& step, std::size_t index) {
    if (run_shared(delivery, step.code, step.payload, 1, index)) {
        return true;
    }

    const MatchState& match = delivery.context();
    ManagerTurnBlock& turn = manager.turn;
    switch (step.code) {
    case ScriptCode::WAIT_FOR_CRATES:
        return match.transient.marked_crates == 0;
    case ScriptCode::WAIT_FOR_TARGETS:
        return match.transient.marked_targets == 0;
    case ScriptCode::RESTART_SEQUENCE:
        turn.setup_queue_index = -1;
        return true;
    case ScriptCode::WAIT_FOR_TURN:
        return script_payload<ScriptTurn>(step.payload).turn <= turn.turn_number;
    default:
        return false;
    }
}

bool round_decided(const MatchState& match) { return match.data.random.game_state != GameState::PLAYING; }

}  // namespace

bool run_event_step(Manager& manager, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ManagerTurnBlock& turn = manager.turn;
    const std::int32_t count = match.settings.event_queue_count;
    while (turn.event_queue_index < count && !round_decided(match)) {
        const auto index = static_cast<std::size_t>(turn.event_queue_index);
        if (index >= match.setup.mission_events.size()) {
            match.unported.note("an event past the mission's records");
            return false;
        }

        // A copy: an entry that places things may grow the match's lists.
        const MissionEvent event = match.setup.mission_events[index];
        if (turn.turn_number > event.turn) {
            ++turn.event_queue_index;
            continue;
        }

        if (turn.turn_number < event.turn || !run_event(manager, delivery, event, index)) {
            return false;
        }

        ++turn.event_queue_index;
        return true;
    }

    return false;
}

std::int32_t run_setup_queue(Manager& manager, MatchDelivery& delivery) {
    MatchState& match = delivery.context();
    ManagerTurnBlock& turn = manager.turn;
    const std::int32_t count = match.settings.setup_queue_count;
    std::int32_t run = 0;
    while (turn.setup_queue_index < count && !round_decided(match) && turn.setup_queue_call_pending == 0 &&
           turn.setup_queue_blocked == 0) {
        const auto index = static_cast<std::size_t>(turn.setup_queue_index);
        if (index >= match.setup.mission_steps.size()) {
            match.unported.note("a setup step past the mission's records");
            return run;
        }

        const MissionStep step = match.setup.mission_steps[index];
        if (!run_step(manager, delivery, step, index)) {
            return run;
        }

        ++turn.setup_queue_index;
        ++run;
    }

    return run;
}

std::array<std::uint8_t, 128> script_text_of(const MatchState& match, const LineText& text) {
    std::array<std::uint8_t, 128> words{};
    if (text.kind != LineTextKind::SCRIPT_TEXT || text.id < 0) {
        return words;
    }

    const auto index = static_cast<std::size_t>(text.id);
    const ScriptPayload* payload = nullptr;
    if (text.number == 0 && index < match.setup.mission_events.size()) {
        payload = &match.setup.mission_events[index].payload;
    } else if (text.number == 1 && index < match.setup.mission_steps.size()) {
        payload = &match.setup.mission_steps[index].payload;
    }

    if (payload != nullptr) {
        words = *payload;
        words.back() = 0;
    }

    return words;
}

}  // namespace wh::sim
