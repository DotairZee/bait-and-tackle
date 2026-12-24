// SPDX-License-Identifier: GPL-3.0-or-later
// wh-bot-proof: a bare-bones bot plays a local match against itself, with the
// keys and the mouse alone, as a player at the keyboard does, and the round
// is saved as WA saves it. A proof that a bot of Bait & Tackle's own can play
// a match that stays a plain recording of WA's.
//
//   wh-bot-proof --game-dir DIR [--item NAME] [--seed N] [--teams N] [--alliances SIDES] [--worms N] [--most-turns N]
//                [--trace N] [--online 1] [--bt 1] [--arsenal TEAMS] [--replies TEAMS] [--rope TEAMS] [--think N] [--display-hz N] [--difficulty NAMES] [--personality NAMES] [--misses 1]
//                [--rules NAME] [--scheme NAME] [--bt-scheme NAME] [--land SIZE] [--vehicles N] [--on-foot TEAMS]
//
// With --arsenal the teams named by their numbers (12 for the first and the
// second) play a real match on Intermediate as it is: each turn wh-bot's
// arsenal planner picks its own item and how to use it, within N thousand
// rehearsed frames (--think). The other teams drill the item. The arsenal
// teams named by --replies weigh the enemy's reply too, and those named by
// --rope try rope turns built a move at a time. As the
// match stops the tool says which side won: the one with more worms left, or
// on a tie more health. --alliances says which side each team is on, a digit
// from 1 for each team: 1212 puts the first and the third against the second
// and the fourth. Without it each team is a side. Each turn then also says
// what it took off the team's allies.
//
// With --display-hz the arsenal teams are played as the app plays them
// (wh::bot::Player): the bot thinks on a thread of its own while the match
// runs on in real time, and the match's frames come as a display of N
// frames a second asks for them. A turn agrees with its rehearsal when it
// leaves the teams the health the rehearsal said: the match ran on while
// the bot thought, so its checksum differs. The arsenal teams play at
// Medium unless --difficulty says, with --display-hz or without: easy,
// medium, hard or expert for them all, or a name for each team, commas
// between. --personality names what they care about most the same way:
// balanced, reckless, tactical, vengeful or knock-off. With --misses 1, and
// always with --display-hz, their hands miss as their difficulty's do.
//
// With --online 1 the match is an online round of two machines, the host's
// and a guest's, a team each, joined by a connection inside the program; the
// bot plays each team's turns on its own machine, and each machine saves its
// recording, as WA saves a network game's. The Invisibility is offered only
// so. With --display-hz too, the app's bot plays the host's team on the
// host's machine, as in a game the player hosts, and the guest's machine
// plays its own. As the match stops the tool says at how many steps the two
// machines' matches were compared, and at how many they differed.
//
// With --bt 1 the match is a Bait & Tackle match, with its own weapons'
// starting stock; a drill of one of them (boomerang, sentry-gun and so on)
// is a Bait & Tackle match with nine of it and none of the others, and its
// recording is a .BTgame. A match of more than six teams is one whatever
// --bt says; the tenth team is A where a team is named by its number.
//
// With --vehicles N the match is a Bait & Tackle match with N vehicles and N
// mounted guns on the map; the arsenal teams named by --on-foot leave them be.
//
// With --bt-scheme the match is played by one of Bait & Tackle's own schemes
// (wh::game::BtScheme): tackle-box, workshop, motor-pool, overboard,
// menagerie, slow-burn, full-house or lucky-dip. Where it has the workbench the
// arsenal teams use theirs as the app's bot does.
//
// With --land the match is on a land the Map editor's generator makes, of the
// size named: small, classic, large, huge, giant, wide or tall.
//
// NAME is the item the bot drills each turn, any of the game's 70 or
// Bait & Tackle's 8, named in ITEMS below: bazooka (the default), grenade, aqua-sheep, crate-spy and so
// on. The match's scheme gives the item, and nothing else changes: team
// weapons off, so the scheme's own values hold for the team weapons; the
// utilities only crates give (Crate Spy, Double Time, Crate Shower) come in
// utility crates, which the worms take with the Teleport; the Damage x2 is
// tried on a Bazooka shot the same turn.
//
// Each turn the bot makes plans for its item, each a list of steps (choose
// the item, from its function key or from the weapon panel, face a way, aim,
// set the fuse, hold the fire key, move the pointer and click, swing on the
// rope, let go), and tries every plan in a
// rehearsal: a copy of the match that plays on, frame by frame, with the
// keys the plan's hands press. The hands read the match as they go (the item
// in hand, the aim, the worm's state, the cursor), so a rehearsal and the
// match press the same keys from the same state and play the same steps. The
// bot plays the plan worth the most: health taken from the other teams, less
// twice its own team's, the item used, and for the items that move a worm or
// leave something on the map, how near that comes to the nearest enemy worm.
// The tool prints what each turn was meant to do beside what it did, down to
// the match's checksum at the next turn's start, or at the round's end.
//
// The recording is saved in the game folder's User\Games, as the app saves
// a round.
#include <wh/assets/game_files/mission.hh>
#include <wh/assets/game_files/scheme.hh>
#include <wh/assets/game_files/team.hh>
#include <wh/assets/maps/map.hh>
#include <wh/assets/text/language.hh>
#include <wh/bot/arsenal.hh>
#include <wh/bot/choice.hh>
#include <wh/bot/crafting.hh>
#include <wh/bot/hands.hh>
#include <wh/bot/item_plans.hh>
#include <wh/bot/lull.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/player.hh>
#include <wh/bot/position.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/bot/rules.hh>
#include <wh/bot/turn_record.hh>
#include <wh/controls/commands/cursor.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/commands/weapon_keys.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/events/key.hh>
#include <wh/controls/events/key_event.hh>
#include <wh/controls/events/mouse_button.hh>
#include <wh/controls/events/pointer_button_event.hh>
#include <wh/controls/events/pointer_motion.hh>
#include <wh/controls/panel/weapon_panel.hh>
#include <wh/controls/profile/default_bindings.hh>
#include <wh/filesystem/game_folder.hh>
#include <wh/game/maps/landscape.hh>
#include <wh/game/maps/match_map.hh>
#include <wh/game/match/frame_clock.hh>
#include <wh/game/match/match.hh>
#include <wh/game/rounds/online_round.hh>
#include <wh/game/schemes/bt_schemes.hh>
#include <wh/game/schemes/bt_weapons.hh>
#include <wh/game/schemes/match_scheme.hh>
#include <wh/ids/teams.hh>
#include <wh/ids/weapon.hh>
#include <wh/match_engine/engine.hh>
#include <wh/match_engine/engine_options.hh>
#include <wh/match_engine/round_end.hh>
#include <wh/match_setup/game_schemes.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/match_setup/mission_request.hh>
#include <wh/match_setup/online_request.hh>
#include <wh/protocol/framing.hh>
#include <wh/protocol/lobby/messages.hh>
#include <wh/protocol/lobby/version_info.hh>
#include <wh/protocol/session/session.hh>
#include <wh/sim/checksum/match_checksum.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/crate.hh>
#include <wh/sim/state/manager.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/mine.hh>
#include <wh/sim/state/team.hh>
#include <wh/sim/state/vehicle.hh>
#include <wh/sim/state/weapon_def.hh>
#include <wh/sim/state/worm.hh>
#include <wh/sim/state/worm_state.hh>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>  // NOLINT: a tool measures how long the rehearsals take
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <print>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "bot_tastes.hh"
#include "bot_turn_use.hh"

namespace {

using wh::bot::can_choose;
using wh::bot::Hands;
using wh::bot::healths;
using wh::bot::Moment;
using wh::bot::Plan;
using wh::bot::Rehearsal;
using wh::bot::replay_due;
using wh::bot::RopeAim;
using wh::bot::round_over;
using wh::bot::state_of;
using wh::bot::Tried;
using wh::bot::Turn;
using wh::bot::turn_of;
using wh::bot::Use;
using wh::bot::use_of;
using wh::bot::weapon_of;
using wh::ids::Weapon;

constexpr std::uint64_t FRAME_MS = wh::game::FrameClock::FRAME_MS;
static_assert(FRAME_MS == wh::bot::FRAME_MS);
// A turn in which no key comes ends by itself; past this many frames of a
// match the bot gives up.
constexpr std::uint64_t MOST_FRAMES = 400'000;
// Far more than a turn takes with all that follows it.
constexpr std::uint64_t LONGEST_TURN = 20'000;
constexpr std::uint64_t MS_A_SECOND = 1000;
// The most teams a match has.
constexpr std::size_t MOST_TEAMS = wh::ids::MOST_TEAMS;
// --think counts rehearsed frames in thousands.
constexpr std::int64_t THINK_UNIT = 1000;

struct ItemName {
    std::string_view name;
    Weapon weapon;
};

// Every item, in kind order.
constexpr std::array ITEMS{
    ItemName{.name = "bazooka", .weapon = wh::sim::weapon_kind(1)},
    ItemName{.name = "homing-missile", .weapon = wh::sim::weapon_kind(2)},
    ItemName{.name = "mortar", .weapon = wh::sim::weapon_kind(3)},
    ItemName{.name = "homing-pigeon", .weapon = wh::sim::weapon_kind(4)},
    ItemName{.name = "sheep-launcher", .weapon = wh::sim::weapon_kind(5)},
    ItemName{.name = "grenade", .weapon = wh::sim::weapon_kind(6)},
    ItemName{.name = "cluster-bomb", .weapon = wh::sim::weapon_kind(7)},
    ItemName{.name = "banana-bomb", .weapon = wh::sim::weapon_kind(8)},
    ItemName{.name = "axe", .weapon = wh::sim::weapon_kind(9)},
    ItemName{.name = "earthquake", .weapon = wh::sim::weapon_kind(10)},
    ItemName{.name = "shotgun", .weapon = wh::sim::weapon_kind(11)},
    ItemName{.name = "handgun", .weapon = wh::sim::weapon_kind(12)},
    ItemName{.name = "uzi", .weapon = wh::sim::weapon_kind(13)},
    ItemName{.name = "minigun", .weapon = wh::sim::weapon_kind(14)},
    ItemName{.name = "longbow", .weapon = wh::sim::weapon_kind(15)},
    ItemName{.name = "fire-punch", .weapon = wh::sim::weapon_kind(16)},
    ItemName{.name = "dragon-ball", .weapon = wh::sim::weapon_kind(17)},
    ItemName{.name = "kamikaze", .weapon = wh::sim::weapon_kind(18)},
    ItemName{.name = "suicide-bomber", .weapon = wh::sim::weapon_kind(19)},
    ItemName{.name = "prod", .weapon = wh::sim::weapon_kind(20)},
    ItemName{.name = "dynamite", .weapon = wh::sim::weapon_kind(21)},
    ItemName{.name = "mine", .weapon = wh::sim::weapon_kind(22)},
    ItemName{.name = "sheep", .weapon = wh::sim::weapon_kind(23)},
    ItemName{.name = "super-sheep", .weapon = wh::sim::weapon_kind(24)},
    ItemName{.name = "aqua-sheep", .weapon = wh::sim::weapon_kind(25)},
    ItemName{.name = "mole-bomb", .weapon = wh::sim::weapon_kind(26)},
    ItemName{.name = "air-strike", .weapon = wh::sim::weapon_kind(27)},
    ItemName{.name = "napalm-strike", .weapon = wh::sim::weapon_kind(28)},
    ItemName{.name = "postal-strike", .weapon = wh::sim::weapon_kind(29)},
    ItemName{.name = "mine-strike", .weapon = wh::sim::weapon_kind(30)},
    ItemName{.name = "mole-squadron", .weapon = wh::sim::weapon_kind(31)},
    ItemName{.name = "blowtorch", .weapon = wh::sim::weapon_kind(32)},
    ItemName{.name = "drill", .weapon = wh::sim::weapon_kind(33)},
    ItemName{.name = "girder", .weapon = wh::sim::weapon_kind(34)},
    ItemName{.name = "baseball-bat", .weapon = wh::sim::weapon_kind(35)},
    ItemName{.name = "bridge-kit", .weapon = wh::sim::weapon_kind(36)},
    ItemName{.name = "rope", .weapon = wh::sim::weapon_kind(37)},
    ItemName{.name = "bungee", .weapon = wh::sim::weapon_kind(38)},
    ItemName{.name = "parachute", .weapon = wh::sim::weapon_kind(39)},
    ItemName{.name = "teleport", .weapon = wh::sim::weapon_kind(40)},
    ItemName{.name = "scales", .weapon = wh::sim::weapon_kind(41)},
    ItemName{.name = "super-banana", .weapon = wh::sim::weapon_kind(42)},
    ItemName{.name = "holy-grenade", .weapon = wh::sim::weapon_kind(43)},
    ItemName{.name = "flamethrower", .weapon = wh::sim::weapon_kind(44)},
    ItemName{.name = "salvation-army", .weapon = wh::sim::weapon_kind(45)},
    ItemName{.name = "mb-bomb", .weapon = wh::sim::weapon_kind(46)},
    ItemName{.name = "petrol-bomb", .weapon = wh::sim::weapon_kind(47)},
    ItemName{.name = "skunk", .weapon = wh::sim::weapon_kind(48)},
    ItemName{.name = "ming-vase", .weapon = wh::sim::weapon_kind(49)},
    ItemName{.name = "sheep-strike", .weapon = wh::sim::weapon_kind(50)},
    ItemName{.name = "carpet-bomb", .weapon = wh::sim::weapon_kind(51)},
    ItemName{.name = "mad-cow", .weapon = wh::sim::weapon_kind(52)},
    ItemName{.name = "old-woman", .weapon = wh::sim::weapon_kind(53)},
    ItemName{.name = "donkey", .weapon = wh::sim::weapon_kind(54)},
    ItemName{.name = "nuke", .weapon = wh::sim::weapon_kind(55)},
    ItemName{.name = "armageddon", .weapon = wh::sim::weapon_kind(56)},
    ItemName{.name = "skip-go", .weapon = wh::sim::weapon_kind(57)},
    ItemName{.name = "surrender", .weapon = wh::sim::weapon_kind(58)},
    ItemName{.name = "select-worm", .weapon = wh::sim::weapon_kind(59)},
    ItemName{.name = "freeze", .weapon = wh::sim::weapon_kind(60)},
    ItemName{.name = "magic-bullet", .weapon = wh::sim::weapon_kind(61)},
    ItemName{.name = "jet-pack", .weapon = wh::sim::weapon_kind(62)},
    ItemName{.name = "low-gravity", .weapon = wh::sim::weapon_kind(63)},
    ItemName{.name = "fast-walk", .weapon = wh::sim::weapon_kind(64)},
    ItemName{.name = "laser-sight", .weapon = wh::sim::weapon_kind(65)},
    ItemName{.name = "invisibility", .weapon = wh::sim::weapon_kind(66)},
    ItemName{.name = "damage-x2", .weapon = wh::sim::weapon_kind(67)},
    ItemName{.name = "crate-spy", .weapon = wh::sim::weapon_kind(68)},
    ItemName{.name = "double-time", .weapon = wh::sim::weapon_kind(69)},
    ItemName{.name = "crate-shower", .weapon = wh::sim::weapon_kind(70)},
    // Bait & Tackle's own, drilled in a Bait & Tackle match.
    ItemName{.name = "homing-cluster-bomb", .weapon = Weapon::HOMING_CLUSTER_BOMB},
    ItemName{.name = "homing-air-strike", .weapon = Weapon::HOMING_AIR_STRIKE},
    ItemName{.name = "cloned-sheep", .weapon = Weapon::CLONED_SHEEP},
    ItemName{.name = "boomerang", .weapon = Weapon::BOOMERANG},
    ItemName{.name = "sticky-grenade", .weapon = Weapon::STICKY_GRENADE},
    ItemName{.name = "sentry-gun", .weapon = Weapon::SENTRY_GUN},
    ItemName{.name = "buffalo-of-lies", .weapon = Weapon::BUFFALO_OF_LIES},
    ItemName{.name = "black-hole-grenade", .weapon = Weapon::BLACK_HOLE_GRENADE},
    // The crafted ones, drilled in a match with crafting on: each team makes one a turn.
    ItemName{.name = "triple-barrel-shotgun", .weapon = Weapon::TRIPLE_BARREL_SHOTGUN},
    ItemName{.name = "laser-shotgun", .weapon = Weapon::LASER_SHOTGUN},
    ItemName{.name = "mega-punch", .weapon = Weapon::MEGA_PUNCH},
    ItemName{.name = "alloy-bat", .weapon = Weapon::ALLOY_BAT},
    ItemName{.name = "double-prod", .weapon = Weapon::DOUBLE_PROD},
    ItemName{.name = "furious-prod", .weapon = Weapon::FURIOUS_PROD},
    ItemName{.name = "bazooka-pie", .weapon = Weapon::BAZOOKA_PIE},
    ItemName{.name = "homing-clustile", .weapon = Weapon::HOMING_CLUSTILE},
    ItemName{.name = "cluster-bomb-mk2", .weapon = Weapon::CLUSTER_BOMB_MK2},
    ItemName{.name = "delayed-clusters", .weapon = Weapon::DELAYED_CLUSTERS},
    ItemName{.name = "holy-mine-grenade", .weapon = Weapon::HOLY_MINE_GRENADE},
    ItemName{.name = "poisoned-dynamite", .weapon = Weapon::POISONED_DYNAMITE},
    ItemName{.name = "barbecued-sheep", .weapon = Weapon::BARBECUED_SHEEP},
    ItemName{.name = "super-flatulence-sheep", .weapon = Weapon::SUPER_FLATULENCE_SHEEP},
    ItemName{.name = "agile-old-lady", .weapon = Weapon::AGILE_OLD_LADY},
    ItemName{.name = "demon-strike", .weapon = Weapon::DEMON_STRIKE},
    ItemName{.name = "stinking-carpet-bomb", .weapon = Weapon::STINKING_CARPET_BOMB},
    ItemName{.name = "full-blow-torch", .weapon = Weapon::FULL_BLOW_TORCH},
    ItemName{.name = "safe-teleport", .weapon = Weapon::SAFE_TELEPORT},
    ItemName{.name = "wormageddon", .weapon = Weapon::WORMAGEDDON},
};

// The Bait & Tackle choice of a match: none for a WA match; for a drill of
// one of Bait & Tackle's kinds, nine of it from the first turn and none of
// the others; else the kinds' starting stock.
wh::sim::setup::BtChoice bt_choice(bool bt, Weapon drilled, bool drill) {
    if (!bt && !wh::ids::bt_weapon(drilled)) {
        return {};
    }

    wh::sim::setup::BtChoice choice{.on = true};
    if (drill && wh::ids::crafted_weapon(drilled)) {
        choice.crafting = {
            .on = true, .starting_parts = wh::sim::PartSupply::LOTS, .part_crates = wh::sim::PartSupply::NONE};
    } else if (drill && wh::ids::bt_weapon(drilled)) {
        constexpr std::int32_t DRILL_AMMO = 9;
        std::array<wh::sim::BtWeaponRow, wh::sim::BT_WEAPON_COUNT> rows{};
        rows.at(wh::ids::bt_weapon_index(drilled)) = {.ammo = DRILL_AMMO, .delay = 0};
        choice.rows = rows;
    }

    return choice;
}

// The scheme a drill of `weapon` plays: Intermediate, with nine of the item
// for every team from the first turn, and the super weapons allowed.
wh::game::MatchScheme drill_scheme(const wh::assets::BuiltinSchemes& builtins, Weapon weapon) {
    const wh::game::MatchScheme intermediate(builtins);
    std::array<std::uint8_t, wh::game::MATCH_SCHEME_SIZE> bytes{};
    std::ranges::copy(intermediate.bytes(), bytes.begin());
    constexpr std::uint8_t DRILL_AMMO = 9;
    constexpr std::size_t VALUE_SIZE = 4;
    constexpr std::size_t AMMO = 0;
    constexpr std::size_t DELAY = 2;
    // The Aqua Sheep is the Super Sheep's slot with its scheme option on.
    const Weapon slot = weapon == Weapon::AQUA_SHEEP ? Weapon::SUPER_SHEEP : weapon;
    if (weapon == Weapon::AQUA_SHEEP) {
        bytes[std::to_underlying(wh::assets::SchemeOption::AQUA_SHEEP)] = 1;
    }

    // Team weapons off: with them on, the rules write the eight team weapons'
    // own values over the scheme's (the Super Sheep waits seven turns).
    bytes[std::to_underlying(wh::assets::SchemeOption::TEAM_WEAPONS)] = 0;
    bytes[std::to_underlying(wh::assets::SchemeOption::SUPER_WEAPONS)] = 1;
    const bool from_crate =
        weapon == Weapon::CRATESPY || weapon == Weapon::DOUBLE_TIME || weapon == Weapon::CRATE_SHOWER;
    for (std::size_t index = 0; index < wh::assets::SCHEME_WEAPON_COUNT && !from_crate; ++index) {
        if (wh::assets::weapon_kind(static_cast<wh::assets::SchemeWeapon>(index)) == slot) {
            const std::size_t at = wh::assets::SCHEME_WEAPONS_OFFSET + (VALUE_SIZE * index);
            bytes[at + AMMO] = DRILL_AMMO;
            bytes[at + DELAY] = 0;
        }
    }

    for (std::size_t index = 0; index < wh::assets::SCHEME_SUPER_WEAPON_COUNT; ++index) {
        if (wh::assets::weapon_kind(static_cast<wh::assets::SchemeSuperWeapon>(index)) == slot) {
            const std::size_t at = wh::assets::SCHEME_SUPER_WEAPONS_OFFSET + (VALUE_SIZE * index);
            bytes[at + AMMO] = DRILL_AMMO;
            bytes[at + DELAY] = 0;
        }
    }

    // The utilities only crates give: the crates after each turn are all
    // utility crates, none holding the scheme's other utilities, and the
    // worms have the Teleport to take them with.
    if (from_crate) {
        constexpr std::size_t CRATES = 3;
        constexpr std::uint8_t ALWAYS = 100;
        constexpr std::uint8_t MOST_CRATES = 5;
        bytes[std::to_underlying(wh::assets::SchemeOption::WEAPON_CRATE_PROBABILITY)] = 0;
        bytes[std::to_underlying(wh::assets::SchemeOption::HEALTH_CRATE_PROBABILITY)] = 0;
        bytes[std::to_underlying(wh::assets::SchemeOption::UTILITY_CRATE_PROBABILITY)] = ALWAYS;
        for (const wh::assets::SchemeWeapon utility :
             {wh::assets::SchemeWeapon::JET_PACK, wh::assets::SchemeWeapon::LOW_GRAVITY,
              wh::assets::SchemeWeapon::LASER_SIGHT, wh::assets::SchemeWeapon::FAST_WALK,
              wh::assets::SchemeWeapon::INVISIBILITY, wh::assets::SchemeWeapon::DAMAGE_X2}) {
            const bool drilled = wh::assets::weapon_kind(utility) == weapon;
            bytes[wh::assets::SCHEME_WEAPONS_OFFSET + (VALUE_SIZE * std::to_underlying(utility)) + CRATES] =
                drilled ? MOST_CRATES : 0;
        }

        const std::size_t teleport =
            wh::assets::SCHEME_WEAPONS_OFFSET + (VALUE_SIZE * std::to_underlying(wh::assets::SchemeWeapon::TELEPORT));
        bytes[teleport + AMMO] = DRILL_AMMO;
        bytes[teleport + DELAY] = 0;
    }

    // A Bazooka for the Damage x2 to double.
    if (weapon == Weapon::DAMAGEX2) {
        const std::size_t bazooka =
            wh::assets::SCHEME_WEAPONS_OFFSET + (VALUE_SIZE * std::to_underlying(wh::assets::SchemeWeapon::BAZOOKA));
        bytes[bazooka + AMMO] = DRILL_AMMO;
        bytes[bazooka + DELAY] = 0;
    }

    return {wh::game::MatchScheme::CUSTOM, false, bytes};
}

std::string joined(std::span<const std::int32_t> values) {
    std::string text;
    for (const std::int32_t value : values) {
        text += std::format("{}{}", text.empty() ? "" : " ", value);
    }

    return text;
}

std::optional<std::uint32_t> number(std::string_view text) {
    std::uint32_t value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }

    return value;
}

// The match a machine plays as it stands, for a rehearsal to copy.
Moment moment_of(wh::game::Match& match, const wh::controls::Devices& devices, std::uint64_t now_ms) {
    return {.state = match.state(),
            .input = *match.input(),
            .devices = devices,
            .now_ms = now_ms,
            .timing = match.timing_phase(),
            .online = match.online()};
}

// The worms and vehicles of `state` that still move, for a match that hangs.
std::string still_moving(const wh::sim::MatchState& state) {
    std::string words = std::format(" physics held {} frames", state.data.frame.physics_countdown);
    const auto add = [&words](std::string_view name, std::int32_t kind, const wh::sim::EntityBlock& entity) {
        words += std::format("; {} {} at {} {} speed {} {}, resting {}, active {}, drowned {}", name, kind,
                             entity.x.whole(), entity.y.whole(), entity.speed_x.raw(), entity.speed_y.raw(),
                             entity.resting, entity.active_this_tick, entity.drowned);
    };
    for (const auto& node : state.objects) {
        if (node.removed) {
            continue;
        }

        if (const auto* const vehicle = std::get_if<wh::sim::Vehicle>(&node.kind)) {
            add("vehicle", std::to_underlying(vehicle->block.kind), vehicle->entity.block);
            words +=
                std::format(", drive {}, wrecked {}, action {}, falling {}", vehicle->block.drive,
                            vehicle->block.wrecked, std::to_underlying(vehicle->block.action), vehicle->block.falling);
        } else if (const auto* const worm = std::get_if<wh::sim::Worm>(&node.kind)) {
            add("worm in state", worm->entity.block.state, worm->entity.block);
        }
    }

    return words;
}

// The name ITEMS gives `weapon`, or Bait & Tackle's own name for a kind of its
// own that no drill names.
std::string_view item_name(Weapon weapon) {
    const auto found = std::ranges::find(ITEMS, weapon, &ItemName::weapon);
    if (found != ITEMS.end()) {
        return found->name;
    }

    return wh::ids::bt_weapon(weapon) ? wh::game::bt_weapon_name(weapon) : std::string_view("nothing");
}

// One end of a connection inside this program: what it sends, its peer
// receives, as the two ends of a TCP connection on one machine.
class PipeEnd final : public wh::protocol::session::Link {
public:
    [[nodiscard]] bool connected() const override { return open_; }

    [[nodiscard]] bool connecting() const override { return false; }

    [[nodiscard]] std::int32_t send_backlog() const override { return 0; }

    std::expected<std::vector<std::uint8_t>, std::int32_t> receive(std::size_t /*capacity*/) override {
        if (inbox_.empty()) {
            return std::unexpected(WOULD_BLOCK);
        }

        std::vector<std::uint8_t> next = std::move(inbox_.front());
        inbox_.pop_front();
        return next;
    }

    std::expected<void, std::int32_t> send(std::span<const std::uint8_t> body) override {
        if (peer_ != nullptr) {
            peer_->inbox_.emplace_back(body.begin(), body.end());
        }

        return {};
    }

    std::int32_t close(wh::protocol::session::LeaveReason /*reason*/) override {
        open_ = false;
        return 0;
    }

    void set_channel(wh::protocol::framing::Channel /*channel*/) override {}

    void join(PipeEnd& peer) {
        peer_ = &peer;
        peer.peer_ = this;
    }

private:
    // The socket error a receive with nothing waiting reads.
    static constexpr std::int32_t WOULD_BLOCK = 10035;
    std::deque<std::vector<std::uint8_t>> inbox_;
    PipeEnd* peer_ = nullptr;
    bool open_ = true;
};

// An online match's machines: the host's and one guest's, a team each.
constexpr std::uint8_t ONLINE_MACHINES = 2;
// The worms of a team, as Match setup gives a new one.
constexpr std::uint8_t TEAM_WORMS = 3;
// The last side --alliances names: WA has six colours.
constexpr char LAST_SIDE = '6';
// The seed's spread into the rolling seed, as an offline drill rolls it.
constexpr std::uint32_t SEED_SPREAD = 2654435761U;

[[nodiscard]] std::string bot_name(std::uint32_t team) { return std::format("Bot {}", static_cast<char>('A' + team)); }

void write_name(std::span<std::uint8_t> field, std::string_view name) {
    std::ranges::transform(name, field.begin(), [](char c) { return static_cast<std::uint8_t>(c); });
}

// The lobby's tables as the host starts the round, for the machine of row
// `slot`: the host's row 0 and the guest's row 1, a team each of its own
// colour, by `scheme` on the map `seed` rolls, at 3.8.1's logic version.
wh::match_setup::OnlineChoices online_choices(const wh::game::MatchScheme& scheme, std::uint32_t seed,
                                              std::uint8_t slot) {
    namespace lobby = wh::protocol::lobby;
    wh::match_setup::OnlineChoices choices;
    std::ranges::copy(scheme.bytes(), choices.scheme.begin());
    choices.builtin_scheme = static_cast<std::int8_t>(scheme.builtin());
    const lobby::VersionBlob blob = lobby::encode_version_info({});
    for (std::uint8_t row = 0; row < ONLINE_MACHINES; ++row) {
        const std::string name = bot_name(row);
        auto& player = choices.players.at(row);
        write_name(std::span(player).subspan(lobby::row::NICK), name);
        std::ranges::copy(blob, std::next(player.begin(), lobby::row::BLOB));
        player.at(lobby::row::PRESENT) = 1;
        auto& team = choices.teams.at(row);
        team.at(lobby::team::OWNER) = row;
        team.at(lobby::team::COLOUR) = row;
        write_name(std::span(team).subspan(lobby::team::NAME), name);
        team.at(lobby::team::WORMS) = TEAM_WORMS;
        team.at(lobby::team::ACTIVE) = 1;
    }

    choices.map_thm = wh::assets::write_generated_thm(wh::game::map_header(wh::game::seeded_map(seed)).value());
    choices.seed = seed * SEED_SPREAD;
    choices.logic_version = wh::match_setup::LIVE_LOGIC_VERSION;
    choices.local_slot = slot;
    choices.local_name = bot_name(slot);
    return choices;
}

// Whether the turn of `team` is this machine's to play: offline every
// team's is; over a network, its player's.
[[nodiscard]] bool plays_here(const wh::sim::MatchState& state, std::uint32_t team) {
    return !state.setup.network || state.settings.roster.at(team - 1).player == state.settings.local_player;
}

// How far the worm of `turn` stands from the nearest enemy worm, and where;
// the crates on the map and the nearest of them.
std::string fight_distance(const wh::sim::MatchState& state, Turn turn) {
    const wh::sim::Worm* const worm = wh::bot::worm_of(state, turn.team, turn.worm);
    if (worm == nullptr) {
        return "worm gone";
    }

    const wh::bot::Place at = wh::bot::place_of(*worm);
    const std::vector<wh::bot::Place> crates = wh::bot::crates(state);
    std::string crate_words = "no crate";
    if (!crates.empty()) {
        crate_words = std::format("{} crates, nearest {} px", crates.size(), wh::bot::nearest(at, crates));
    }

    return std::format("worm at {} {}, seen by {}, nearest enemy {} px; {}", at.x, at.y,
                       std::ranges::fold_left(wh::bot::seen_by(state, turn), 0, std::plus{}),
                       wh::bot::nearest(at, wh::bot::enemies(state, turn.team)), crate_words);
}

// A machine of the match and what the bot keeps for it: its keys and
// pointer, the turn it last saw, the plan its hands play and what the plan
// is meant to leave.
struct Machine {
    explicit Machine(wh::game::Match&& made) : match(std::move(made)) {}

    wh::game::Match match;
    wh::controls::Devices devices;
    std::uint32_t last_team = 0;
    // Whether the turn's order to the crafting bench is in, a frame before its
    // plan, so that the plan is rehearsed with it.
    bool ordered = false;
    // The team whose turn this frame's start saw.
    Turn turn;
    // The turn whose end the next turn's start reports.
    Turn reported;
    // Each team's turns that got nowhere, as the app's player counts them.
    wh::bot::Lulls lulls;
    std::optional<Hands> playing;
    std::optional<Tried> expected;
    // With --trace, the chosen plan's rehearsal played beside the match, to
    // find the first frame they part.
    std::unique_ptr<Rehearsal> shadow;
    std::optional<Hands> shadow_hands;
    std::array<std::int64_t, 7> last_effects{};
    // Where each living worm was last seen, by team and slot less one, and
    // whether it lived as the reported turn started: a worm that dies at the
    // water or past the map's sides was knocked off.
    std::array<std::array<wh::bot::Place, wh::bot::MOST_WORMS>, wh::bot::MOST_TEAMS> seen_at{};
    std::array<std::array<bool, wh::bot::MOST_WORMS>, wh::bot::MOST_TEAMS> lived{};
    // The teams' health as the reported turn started.
    std::vector<std::int32_t> health_before;
    // How the reported turn's worm stood as the turn started.
    wh::tools::Standing stood;
};

// Each living worm's place, kept in `machine` as each frame starts.
void watch_worms(Machine& machine) {
    const wh::sim::MatchState& state = machine.match.state();
    for (std::uint32_t team = 1; team <= state.data.teams.team_count && team <= wh::bot::MOST_TEAMS; ++team) {
        for (std::uint32_t slot = 1; slot <= wh::bot::MOST_WORMS; ++slot) {
            const wh::sim::Worm* const worm = wh::bot::worm_of(state, team, slot);
            if (worm != nullptr && wh::bot::health_of(state, team, slot) > 0) {
                machine.seen_at.at(team - 1).at(slot - 1) = wh::bot::place_of(*worm);
            }
        }
    }
}

// Which worms live now, kept in `machine` as a turn starts.
void note_living(Machine& machine) {
    const wh::sim::MatchState& state = machine.match.state();
    for (std::uint32_t team = 1; team <= wh::bot::MOST_TEAMS; ++team) {
        for (std::uint32_t slot = 1; slot <= wh::bot::MOST_WORMS; ++slot) {
            machine.lived.at(team - 1).at(slot - 1) =
                team <= state.data.teams.team_count && wh::bot::health_of(state, team, slot) > 0;
        }
    }
}

// The health and the worms the turn of `team` cost its allies, its own team
// left out.
std::string allies_lost(const Machine& machine, std::uint32_t team) {
    const wh::sim::MatchState& state = machine.match.state();
    const std::vector<std::int32_t> now = healths(state);
    const std::vector<std::int32_t>& before = machine.health_before;
    std::int32_t health = 0;
    std::int32_t worms = 0;
    for (std::uint32_t ally = 1; ally <= now.size() && ally <= before.size(); ++ally) {
        if (ally == team || !wh::bot::same_side(state, team, ally)) {
            continue;
        }

        health += std::max(before[ally - 1] - now[ally - 1], 0);
        for (std::uint32_t slot = 1; slot <= wh::bot::MOST_WORMS; ++slot) {
            const bool died = machine.lived.at(ally - 1).at(slot - 1) && wh::bot::health_of(state, ally, slot) <= 0;
            worms += died ? 1 : 0;
        }
    }

    return std::format("allies lost {} health and {} worms", health, worms);
}

// The enemy worms of `team` that died since the turn started: how many were
// knocked off, at the water or past the map's sides, and how many were not.
std::string kills_of(const Machine& machine, std::uint32_t team) {
    // A worm seen this near the water as it died went into it.
    constexpr std::int32_t AT_WATER = 30;
    const wh::sim::MatchState& state = machine.match.state();
    std::int32_t knocked = 0;
    std::int32_t other = 0;
    for (std::uint32_t enemy = 1; enemy <= state.data.teams.team_count && enemy <= wh::bot::MOST_TEAMS; ++enemy) {
        for (std::uint32_t slot = 1; slot <= wh::bot::MOST_WORMS; ++slot) {
            if (wh::bot::same_side(state, enemy, team) || !machine.lived.at(enemy - 1).at(slot - 1) ||
                wh::bot::health_of(state, enemy, slot) > 0) {
                continue;
            }

            const wh::bot::Place last = machine.seen_at.at(enemy - 1).at(slot - 1);
            const bool off =
                last.y >= state.data.frame.water_level - AT_WATER || last.x < 0 || last.x >= state.landscape.mask.width;
            ++(off ? knocked : other);
        }
    }

    return std::format("enemy worms knocked off {}, killed otherwise {}", knocked, other);
}

// The settings of a match like a community scheme's: Intermediate's bytes
// with the scheme's turn, health, crates, land and items put in, the items
// not named left out. A Roper's and a BnG's are what the league games play
// with; a Shopper's and a Fort's are of what players say of them.
wh::game::MatchScheme community_scheme(const wh::assets::BuiltinSchemes& builtins, wh::bot::SchemeRules kind) {
    using wh::assets::SchemeOption;
    using wh::assets::SchemeWeapon;
    using wh::bot::SchemeRules;

    constexpr std::size_t VALUE_SIZE = 4;
    constexpr std::size_t CRATES = 3;
    constexpr std::uint8_t ENDLESS = 10;
    constexpr std::uint8_t ALWAYS = 100;
    constexpr std::uint8_t LEAGUE_TURN = 15;
    constexpr std::uint8_t SHOPPER_TURN = 45;
    constexpr std::uint8_t LEAGUE_HEALTH = 200;
    const wh::game::MatchScheme intermediate(builtins);
    std::array<std::uint8_t, wh::game::MATCH_SCHEME_SIZE> bytes{};
    std::ranges::copy(intermediate.bytes(), bytes.begin());
    const auto set = [&bytes](SchemeOption option, std::uint8_t value) { bytes[std::to_underlying(option)] = value; };
    const bool shopper = kind == SchemeRules::SHOPPER;
    const bool roper = kind == SchemeRules::ROPER;
    const bool league = roper || kind == SchemeRules::BNG;
    set(SchemeOption::TEAM_WEAPONS, 0);
    set(SchemeOption::SUPER_WEAPONS, 0);
    set(SchemeOption::WEAPON_CRATE_PROBABILITY, shopper ? ALWAYS : 0);
    set(SchemeOption::HEALTH_CRATE_PROBABILITY, roper ? ALWAYS : 0);
    set(SchemeOption::UTILITY_CRATE_PROBABILITY, 0);
    set(SchemeOption::INDESTRUCTIBLE_LAND, shopper || roper ? 1 : 0);
    set(SchemeOption::TURN_TIME, league ? LEAGUE_TURN : SHOPPER_TURN);
    set(SchemeOption::ARTILLERY_MODE, kind == SchemeRules::BNG ? 1 : 0);
    if (league) {
        set(SchemeOption::INITIAL_WORM_ENERGY, LEAGUE_HEALTH);
    }

    std::vector<SchemeWeapon> endless{SchemeWeapon::BAZOOKA, SchemeWeapon::GRENADE};
    if (shopper) {
        endless.insert(endless.end(), {SchemeWeapon::SHOTGUN, SchemeWeapon::FIRE_PUNCH, SchemeWeapon::PROD,
                                       SchemeWeapon::NINJA_ROPE, SchemeWeapon::PARACHUTE});
    } else if (roper) {
        endless.insert(endless.end(), {SchemeWeapon::MINE, SchemeWeapon::NINJA_ROPE, SchemeWeapon::PARACHUTE});
    } else if (kind == SchemeRules::BNG) {
        endless.insert(endless.end(), {SchemeWeapon::TELEPORT, SchemeWeapon::LOW_GRAVITY});
    } else {
        endless.insert(endless.end(), {SchemeWeapon::SHOTGUN, SchemeWeapon::TELEPORT, SchemeWeapon::GIRDER});
    }

    for (std::size_t index = 0; index < wh::assets::SCHEME_WEAPON_COUNT; ++index) {
        const std::size_t at = wh::assets::SCHEME_WEAPONS_OFFSET + (VALUE_SIZE * index);
        const bool given = std::ranges::contains(endless, static_cast<SchemeWeapon>(index));
        // Its ammunition and its delay; its power and its share of the
        // crates stay Intermediate's, one of a crate's at least.
        bytes[at] = given ? ENDLESS : 0;
        bytes[at + 2] = 0;
        bytes[at + CRATES] = given ? std::uint8_t{0} : std::max<std::uint8_t>(bytes[at + CRATES], 1);
    }

    return {wh::game::MatchScheme::CUSTOM, false, bytes};
}

// The names --bt-scheme takes.
constexpr std::array<std::pair<std::string_view, wh::game::BtScheme>, wh::game::BT_SCHEMES.size()> BT_SCHEME_NAMES{{
    {"tackle-box", wh::game::BtScheme::TACKLE_BOX},
    {"workshop", wh::game::BtScheme::WORKSHOP},
    {"motor-pool", wh::game::BtScheme::MOTOR_POOL},
    {"overboard", wh::game::BtScheme::OVERBOARD},
    {"menagerie", wh::game::BtScheme::MENAGERIE},
    {"slow-burn", wh::game::BtScheme::SLOW_BURN},
    {"full-house", wh::game::BtScheme::FULL_HOUSE},
    {"lucky-dip", wh::game::BtScheme::LUCKY_DIP},
}};

// One of Bait & Tackle's own schemes, WA's half of it.
wh::game::MatchScheme own_scheme(const wh::assets::BuiltinSchemes& builtins, wh::game::BtScheme scheme) {
    const wh::game::MatchScheme intermediate(builtins);
    return {wh::game::MatchScheme::CUSTOM, false, wh::game::bt_scheme_bytes(scheme, intermediate.bytes())};
}

// The map `seed` rolls, with a cavern's roof for the rope.
wh::game::MatchMapSource cavern_map(std::uint32_t seed) {
    wh::assets::MapHeader header = wh::game::map_header(wh::game::seeded_map(seed)).value();
    header.cavern = 1;
    return header;
}

// The lands --land names.
constexpr std::array<std::pair<std::string_view, wh::game::LandscapeSize>, 7> LANDS{{
    {"small", wh::game::LandscapeSize::SMALL},
    {"classic", wh::game::LandscapeSize::CLASSIC},
    {"large", wh::game::LandscapeSize::LARGE},
    {"huge", wh::game::LandscapeSize::VERY_LARGE},
    {"giant", wh::game::LandscapeSize::GIANT},
    {"wide", wh::game::LandscapeSize::WIDE},
    {"tall", wh::game::LandscapeSize::TALL},
}};

// The map `seed` rolls, of the size named.
std::expected<wh::game::MatchMapSource, std::string> sized_map(std::uint32_t seed, wh::game::LandscapeSize size,
                                                               const std::filesystem::path& game_dir) {
    const wh::assets::MapHeader header = wh::game::map_header(wh::game::seeded_map(seed)).value();
    wh::game::Landscape land = wh::game::new_landscape(header, {});
    land.size = size;
    wh::game::fit_landscape(land, {});
    return wh::game::landscape_thm(land, game_dir).transform([](std::vector<std::uint8_t>&& thm) {
        return wh::game::MatchMapSource(wh::game::MapFile{std::move(thm)});
    });
}

// A team as an option names it, 1 to 9 and A.
std::optional<std::size_t> team_named(char name) {
    constexpr std::string_view NAMES = "123456789A";
    static_assert(NAMES.size() == MOST_TEAMS);
    const std::size_t at = NAMES.find(name);
    return at == std::string_view::npos ? std::nullopt : std::optional(at + 1);
}

// The words for a turn under the community schemes' rules: whether it
// attacks, the crates it takes, and the rule it breaks.
struct RuledTurns {
    std::size_t turns = 0;
    std::size_t attacks = 0;
    std::size_t took_crate = 0;
    std::size_t broken = 0;
    std::size_t hurt = 0;
};

std::string_view breach_name(wh::bot::Breach breach) {
    constexpr std::array<std::string_view, 9> NAMES{"no crate first",     "not from the rope", "not the leader",
                                                    "only the last team", "over the middle",   "a sitting grenade",
                                                    "a straight bazooka", "a close teleport",  "the fuse"};
    return NAMES.at(static_cast<std::size_t>(std::to_underlying(breach)));
}

// `plan` played once more from `from` with its record kept, counted in
// `counted` and put in words.
std::string ruled_turn(Moment from, const Plan& plan, Turn turn, const wh::bot::RuleSet& rules, RuledTurns& counted) {
    const wh::bot::TurnRecord begun = wh::bot::record_of(from.state, turn);
    from.record = &begun;
    const wh::bot::Rehearsed done = wh::bot::rehearse(from, plan, turn);
    const wh::bot::TurnRecord& record = *done.rehearsal->record();
    const std::optional<wh::bot::Breach> broken = wh::bot::breach(rules, record, done.rehearsal->state());
    const std::vector<std::int32_t> lost = wh::bot::lost_since(record, done.rehearsal->state());
    std::int32_t hurt = 0;
    for (std::size_t team = 0; team < lost.size(); ++team) {
        hurt += wh::bot::same_side(from.state, static_cast<std::uint32_t>(team + 1), turn.team)
                    ? 0
                    : std::max(lost[team], 0);
    }

    const bool attacked =
        std::ranges::any_of(record.shots, [](const auto& shot) { return wh::bot::is_attack(shot.weapon); });
    ++counted.turns;
    counted.attacks += attacked ? 1U : 0U;
    counted.hurt += attacked && hurt > 0 ? 1U : 0U;
    counted.took_crate += record.crates.empty() ? 0U : 1U;
    counted.broken += broken ? 1U : 0U;
    return std::format(
        "{}, {} crates taken of {} asked for on the map, {} health off the enemy, {}",
        attacked ? "attacks" : "does not attack", record.crates.size(),
        wh::bot::crates_asked_for(from.state, rules.crate).size(), hurt,
        broken ? std::format("BREAKS A RULE: {}", breach_name(*broken)) : std::string("keeps the rules"));
}

// `names`, one for every team or one for each with commas between, put in
// `teams`. False if one of them is not in `known`.
template <typename Value, std::size_t KNOWN>
bool name_each(const std::array<std::pair<std::string_view, Value>, KNOWN>& known, std::string_view names,
               std::array<Value, wh::bot::MOST_TEAMS>& teams) {
    std::size_t team = 0;
    for (const auto part : std::views::split(names, ',')) {
        const std::optional<Value> value = wh::tools::value_named(known, std::string_view(part));
        if (!value || team == teams.size()) {
            return false;
        }

        // The last named stands for the teams after it too.
        std::fill(teams.begin() + static_cast<std::ptrdiff_t>(team), teams.end(), *value);
        ++team;
    }

    return true;
}

}  // namespace

int main(int argc, char** argv) {
    std::filesystem::path game_dir;
    std::uint32_t seed = 1;
    std::uint32_t teams = 2;
    // The worms of each team of a match offline: more turns to a round, so its
    // winner owes less to who plays first.
    std::uint32_t worms = TEAM_WORMS;
    // The side of each team, a digit each: every team its own by default.
    std::string_view alliances;
    std::uint32_t most_turns = 12;
    std::uint32_t trace = 0;
    std::uint32_t online = 0;
    // With --bt 1, a Bait & Tackle match; a drill of one of its kinds is one.
    bool bt = false;
    std::int64_t think_frames = wh::bot::DEFAULT_THINK_FRAMES;
    std::uint32_t display_hz = 0;
    // The arsenal teams' levels and personalities, by their numbers less one.
    std::array<wh::bot::Difficulty, wh::bot::MOST_TEAMS> difficulties{};
    difficulties.fill(wh::bot::Difficulty::MEDIUM);
    std::array<wh::bot::Personality, wh::bot::MOST_TEAMS> personalities{};
    bool misses = false;
    // The teams (from 1) the arsenal planner plays; the others drill the item.
    std::array<bool, MOST_TEAMS + 1> arsenal{};
    // The arsenal teams that weigh the enemy's reply.
    std::array<bool, MOST_TEAMS + 1> replies{};
    // The arsenal teams that try the rope's turns.
    std::array<bool, MOST_TEAMS + 1> rope{};
    // The vehicles on the map, and as many mounted guns; the arsenal teams that
    // never climb into one.
    std::uint32_t vehicles = 0;
    std::array<bool, MOST_TEAMS + 1> on_foot{};
    // The rules the arsenal teams keep to, and the community scheme the match
    // is played on, those rules' own unless --scheme says.
    std::optional<wh::bot::SchemeRules> rules;
    std::optional<wh::bot::SchemeRules> settings;
    // The scheme of Bait & Tackle's own the match is played by.
    std::optional<wh::game::BtScheme> bt_scheme;
    // The size of land --land names.
    std::optional<wh::game::LandscapeSize> land;
    std::size_t workers = 1;
    ItemName item = ITEMS[0];
    // With --rules, none, shopper, roper, fort or bng, the arsenal teams keep to
    // the rules players agree on for that community scheme (wh::bot::RuleSet),
    // and the match is played on settings like the scheme's, a Shopper and a
    // Roper in a cavern for the rope to hold on to. --scheme names the settings
    // alone, for a match of them without the rules. Each turn then says whether
    // it attacked, the crates it took and the rule it broke, and the tool ends
    // with how many turns did.
    //
    // With --training or --mission, the lesson or mission played from its
    // .wam file; team 1 is the player's.
    std::optional<wh::assets::MissionKind> mission_kind;
    std::int32_t mission_number = 0;
    const std::vector<std::string_view> args(argv + 1, argv + argc);
    bool understood = args.size() % 2 == 0;
    for (std::size_t index = 0; index + 1 < args.size(); index += 2) {
        const std::string_view value = args[index + 1];
        const auto named = std::ranges::find(ITEMS, value, &ItemName::name);
        const std::optional<std::uint32_t> count = number(value);
        if (args[index] == "--game-dir") {
            game_dir = value;
        } else if (args[index] == "--difficulty") {
            understood = understood && name_each(wh::tools::DIFFICULTIES, value, difficulties);
        } else if (args[index] == "--personality") {
            understood = understood && name_each(wh::tools::PERSONALITIES, value, personalities);
        } else if (args[index] == "--rules" || args[index] == "--scheme") {
            const auto kind = wh::tools::value_named(wh::tools::SCHEME_RULES, value);
            understood = understood && kind.has_value();
            (args[index] == "--rules" ? rules : settings) = kind;
        } else if (args[index] == "--bt-scheme") {
            bt_scheme = wh::tools::value_named(BT_SCHEME_NAMES, value);
            understood = understood && bt_scheme.has_value();
        } else if (args[index] == "--land") {
            land = wh::tools::value_named(LANDS, value);
            understood = understood && land.has_value();
        } else if (args[index] == "--misses" && count) {
            misses = *count != 0;
        } else if (args[index] == "--seed" && count) {
            seed = *count;
        } else if (args[index] == "--teams" && count) {
            teams = *count;
        } else if (args[index] == "--alliances") {
            alliances = value;
            understood =
                understood && std::ranges::all_of(value, [](char side) { return side >= '1' && side <= LAST_SIDE; });
        } else if (args[index] == "--worms" && count && *count > 0 && *count <= wh::bot::MOST_WORMS) {
            worms = *count;
        } else if (args[index] == "--trace" && count) {
            trace = *count;
        } else if (args[index] == "--most-turns" && count) {
            most_turns = *count;
        } else if (args[index] == "--online" && count) {
            online = *count;
        } else if (args[index] == "--bt" && count) {
            bt = *count != 0;
        } else if (args[index] == "--vehicles" && count && *count <= std::uint32_t{wh::sim::MOST_VEHICLES}) {
            vehicles = *count;
        } else if (args[index] == "--display-hz" && count && *count > 0) {
            display_hz = *count;
        } else if (args[index] == "--workers" && count) {
            workers = *count;
        } else if (args[index] == "--think" && count) {
            think_frames = static_cast<std::int64_t>(*count) * THINK_UNIT;
        } else if (args[index] == "--arsenal" || args[index] == "--replies" || args[index] == "--rope" ||
                   args[index] == "--on-foot") {
            auto& named_teams = args[index] == "--arsenal"   ? arsenal
                                : args[index] == "--replies" ? replies
                                : args[index] == "--rope"    ? rope
                                                             : on_foot;
            for (const char name : value) {
                const std::optional<std::size_t> team = team_named(name);
                understood = understood && team.has_value();
                if (team) {
                    named_teams.at(*team) = true;
                }
            }
        } else if ((args[index] == "--training" || args[index] == "--mission") && count) {
            mission_kind =
                args[index] == "--training" ? wh::assets::MissionKind::TRAINING : wh::assets::MissionKind::MISSION;
            mission_number = static_cast<std::int32_t>(*count);
        } else if (args[index] == "--item" && named != ITEMS.end()) {
            item = *named;
        } else {
            understood = false;
        }
    }

    // Online, the host's machine and a guest's play a team each.
    understood = understood && (online == 0 || teams == ONLINE_MACHINES);
    understood = understood && (alliances.empty() || (online == 0 && alliances.size() == teams));
    if (!understood) {
        std::println(stderr,
                     "wh-bot-proof --game-dir DIR [--item NAME] [--seed N] [--teams N] [--alliances SIDES] [--worms N] "
                     "[--most-turns N] "
                     "[--trace N] [--online 1] [--bt 1] [--arsenal TEAMS] [--replies TEAMS] [--rope "
                     "TEAMS] [--think N] "
                     "[--display-hz N] [--difficulty NAMES] [--personality NAMES] [--misses 1] [--rules NAME] "
                     "[--scheme NAME] [--bt-scheme NAME] [--land SIZE] [--vehicles N] [--on-foot TEAMS] [--training N "
                     "| --mission N]");
        return 2;
    }

    const wh::filesystem::GameFolder folder(game_dir);
    auto builtins = wh::match_setup::game_builtin_schemes(folder);
    if (!builtins) {
        std::println(stderr, "the game's built-in schemes don't read");
        return 1;
    }

    // A match the arsenal planner plays is Intermediate as it is, or like a
    // community scheme's.
    const bool any_arsenal = std::ranges::contains(arsenal, true);
    const wh::bot::SchemeRules played = settings.value_or(rules.value_or(wh::bot::SchemeRules::NONE));
    const wh::bot::RuleSet kept_rules = wh::bot::rules_of(rules.value_or(wh::bot::SchemeRules::NONE));
    // What a turn is counted against: the rules of the scheme played, kept
    // to or not.
    const wh::bot::RuleSet asked = wh::bot::rules_of(played);
    RuledTurns ruled;
    const bool roofed = played == wh::bot::SchemeRules::SHOPPER || played == wh::bot::SchemeRules::ROPER;
    const wh::game::MatchScheme scheme = bt_scheme                              ? own_scheme(*builtins, *bt_scheme)
                                         : played != wh::bot::SchemeRules::NONE ? community_scheme(*builtins, played)
                                         : any_arsenal                          ? wh::game::MatchScheme(*builtins)
                                                                                : drill_scheme(*builtins, item.weapon);
    // Over a network, the two machines' ends of their connection, which the
    // matches hold until they end.
    std::array<PipeEnd, ONLINE_MACHINES> ends;
    ends[0].join(ends[1]);
    std::vector<std::unique_ptr<Machine>> machines;
    if (online != 0) {
        for (std::uint8_t slot = 0; slot < ONLINE_MACHINES; ++slot) {
            auto made =
                wh::game::Match::start_online(wh::game::OnlineRound{.choices = online_choices(scheme, seed, slot),
                                                                    .links = {&ends.at(slot)},
                                                                    .before = std::nullopt,
                                                                    .rounds_before = 0},
                                              game_dir, *builtins, wh::controls::default_bindings());
            if (!made) {
                std::println(stderr, "machine {}'s match doesn't start: {}", slot, made.error());
                return 1;
            }

            machines.push_back(std::make_unique<Machine>(std::move(made).value()));
        }
    } else if (mission_kind) {
        const auto file_bytes = folder.read(wh::assets::mission_file_path("DATA", *mission_kind, mission_number));
        if (!file_bytes) {
            std::println(stderr, "no such .wam file");
            return 1;
        }

        const bool training = *mission_kind == wh::assets::MissionKind::TRAINING;
        auto file = wh::assets::read_mission(
            *file_bytes, {.kind = *mission_kind, .failed_attempts = training ? wh::assets::TRAINING_ATTEMPTS : 0});
        if (!file) {
            std::println(stderr, "the .wam file doesn't read");
            return 1;
        }

        wh::assets::Team saved;
        saved.name = wh::assets::make_team_name(bot_name(0));
        const wh::match_setup::MissionChoices choices{
            .kind = *mission_kind,
            .file = std::move(*file),
            .human = {.team = saved,
                      .store_index = 0,
                      .alliance = 0,
                      .worm_count = 1,
                      .handicap = 0,
                      .player = std::nullopt},
            .text = [](wh::assets::LanguageString id) { return std::string(wh::assets::language_key(id)); },
            .speech_bank = "English",
            .rolling_seed = seed * SEED_SPREAD,
            .host = {}};
        auto made = wh::game::Match::start_mission(choices, game_dir, *builtins, wh::controls::default_bindings());
        if (!made) {
            std::println(stderr, "the mission doesn't start: {}", made.error());
            return 1;
        }

        machines.push_back(std::make_unique<Machine>(std::move(made).value()));
    } else {
        std::expected<wh::game::MatchMapSource, std::string> map = land     ? sized_map(seed, *land, game_dir)
                                                                   : roofed ? cavern_map(seed)
                                                                            : wh::game::seeded_map(seed);
        if (!map) {
            std::println(stderr, "the land isn't made: {}", map.error());
            return 1;
        }

        wh::game::LocalChoices choices{.scheme = scheme,
                                       .teams = {},
                                       .map = std::move(*map),
                                       .rolling_seed = seed * SEED_SPREAD,
                                       .bt = bt_scheme ? wh::game::bt_scheme_choice(*bt_scheme)
                                                       : bt_choice(bt || vehicles > 0, item.weapon, !any_arsenal)};
        if (!bt_scheme) {
            choices.bt.vehicles.vehicles = static_cast<std::int32_t>(vehicles);
            choices.bt.vehicles.guns = static_cast<std::int32_t>(vehicles);
        }

        for (std::uint32_t team = 0; team < teams; ++team) {
            wh::assets::Team saved;
            saved.name = wh::assets::make_team_name(bot_name(team));

            if (!choices.teams.add(saved, static_cast<std::int8_t>(team))) {
                std::println(stderr, "team {} doesn't go in", team);
                return 1;
            }

            for (std::uint32_t more = 1; more < wh::bot::MOST_WORMS; ++more) {
                choices.teams.step_worms(team, wh::match_setup::StepWay::DOWN);
            }

            for (std::uint32_t more = 1; more < worms; ++more) {
                choices.teams.step_worms(team, wh::match_setup::StepWay::UP);
            }

            // Its colour is its alliance.
            while (!alliances.empty() && choices.teams.teams()[team].alliance != alliances[team] - '1') {
                choices.teams.step_colour(team, wh::match_setup::StepWay::UP, false);
            }
        }

        auto made = wh::game::Match::start(choices, game_dir, *builtins, wh::controls::default_bindings());
        if (!made) {
            std::println(stderr, "the match doesn't start: {}", made.error());
            return 1;
        }

        machines.push_back(std::make_unique<Machine>(std::move(made).value()));
    }

    std::uint64_t now = 0;
    for (auto& machine : machines) {
        machine->match.advance(now, machine->devices);
    }

    // With --display-hz, the arsenal teams' player as the app has it.
    std::optional<wh::bot::Player> player;
    if (display_hz > 0) {
        wh::bot::PlayerOptions options{.teams = {}, .think_frames = think_frames};
        const wh::sim::MatchState& state = machines.front()->match.state();
        for (std::size_t team = 1; team < arsenal.size(); ++team) {
            options.teams.at(team - 1) = arsenal.at(team) && plays_here(state, static_cast<std::uint32_t>(team));
            options.difficulties.at(team - 1) = difficulties.at(team - 1);
            options.personalities.at(team - 1) = personalities.at(team - 1);
        }

        player.emplace(options);
    }

    // Whether the app's bot plays `team` on `machine`, the first alone.
    const auto app_bot = [&](const Machine& machine, std::uint32_t team) {
        return player && &machine == machines.front().get() && player->plays(team);
    };

    // Over a network, each machine's match by its step, for the two to be
    // compared.
    std::array<std::map<std::size_t, std::uint32_t>, ONLINE_MACHINES> checksums;
    std::uint32_t thought_shown = 0;
    std::uint32_t turns = 0;
    std::size_t same = 0;
    std::size_t differ = 0;
    bool stopping = false;
    // A machine's frame up to its keys: what the last turn did, counted as the
    // next starts, and a plan for a turn that starts and is this machine's.
    const auto allies_said = [&alliances](const Machine& machine) {
        return alliances.empty() ? std::string() : "; " + allies_lost(machine, machine.reported.team);
    };

    const auto before_keys = [&](Machine& machine) {
        wh::game::Match& match = machine.match;
        // Once the turn's instant replay is asked for the hands let go, as
        // they do in its rehearsal, and while it plays the match shows the
        // turn again from its start, which is no new turn.
        const bool replay = replay_due(match.state());
        if (replay) {
            machine.playing.reset();
        }

        const Turn turn = replay ? Turn{} : turn_of(match.state());
        machine.turn = turn;
        watch_worms(machine);
        if (turn.team == machine.last_team) {
            return;
        }

        if (turn.team == 0) {
            machine.last_team = 0;
            return;
        }

        machine.lulls.note(match.state(), turn);

        // What the last turn did is counted as the next starts.
        if (machine.expected) {
            const bool agrees = (app_bot(machine, machine.reported.team) ||
                                 wh::sim::match_checksum(match.state()) == machine.expected->checksum) &&
                                healths(match.state()) == machine.expected->after;
            ++(agrees ? same : differ);
            std::println("  health after: meant {}, was {}; the match {}; {}; {}; {}{}",
                         joined(machine.expected->after), joined(healths(match.state())),
                         agrees ? "as rehearsed" : "differs <--", fight_distance(match.state(), machine.reported),
                         kills_of(machine, machine.reported.team),
                         wh::tools::turn_use(machine.stood, wh::tools::standing(match.state(), machine.reported)),
                         allies_said(machine));
            machine.expected.reset();
        }

        machine.playing.reset();
        if (wh::ids::crafted_weapon(item.weapon) && !machine.ordered && plays_here(match.state(), turn.team) &&
            !app_bot(machine, turn.team)) {
            const bool making = match.craft({.team = static_cast<std::int32_t>(turn.team),
                                             .action = wh::sim::CraftAction::MAKE,
                                             .weapon = item.weapon}) == wh::sim::CraftRefusal::NONE;
            std::println("turn {} (team {}): the bench {} one {}", turns + 1, turn.team,
                         making ? "makes" : "can't make", item.name);
            machine.ordered = true;
            return;
        }

        if (match.state().setup.bt.crafting.on && !machine.ordered && turn.team < arsenal.size() &&
            arsenal.at(turn.team) && plays_here(match.state(), turn.team) && !app_bot(machine, turn.team)) {
            const auto order =
                wh::bot::craft_choice(match.state(), turn.team, difficulties.at(turn.team - 1),
                                      personalities.at(turn.team - 1), wh::sim::match_checksum(match.state()));
            if (order && match.craft(*order) == wh::sim::CraftRefusal::NONE) {
                std::println("turn {} (team {}): the bench {} {}", turns + 1, turn.team,
                             order->action == wh::sim::CraftAction::MAKE ? "makes" : "breaks down",
                             item_name(order->weapon));
                machine.ordered = true;
                return;
            }
        }

        machine.ordered = false;
        machine.last_team = turn.team;
        if (!plays_here(match.state(), turn.team)) {
            return;
        }

        if (++turns > most_turns) {
            stopping = true;
            return;
        }

        machine.reported = turn;
        note_living(machine);
        machine.health_before = healths(match.state());
        machine.stood = wh::tools::standing(match.state(), turn);
        if (app_bot(machine, turn.team)) {
            std::println("turn {} (team {}, the app's bot): health {}; {}", turns, turn.team,
                         joined(healths(match.state())), fight_distance(match.state(), turn));
            return;
        }

        if (turn.team < arsenal.size() && arsenal.at(turn.team)) {
            const auto started = std::chrono::steady_clock::now();
            const wh::bot::Thought thought = wh::bot::think(moment_of(match, machine.devices, now), turn,
                                                            {.most_frames = think_frames,
                                                             .taste = {.difficulty = difficulties.at(turn.team - 1),
                                                                       .personality = personalities.at(turn.team - 1),
                                                                       .lull = machine.lulls.of(turn.team)},
                                                             .weigh_replies = replies.at(turn.team),
                                                             .rope = rope.at(turn.team),
                                                             .vehicles = !on_foot.at(turn.team),
                                                             .misses = misses,
                                                             .workers = workers,
                                                             .rules = kept_rules});
            const auto took = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
            std::println("turn {} (team {}, arsenal): health {}; {} plans, {} frames in {:.1f} s; {}: {}, value {}",
                         turns, turn.team, joined(healths(match.state())), thought.plans_tried, thought.frames, took,
                         item_name(thought.weapon), thought.plan.words, thought.value);
            if (asked.any()) {
                std::println("  {}",
                             ruled_turn(moment_of(match, machine.devices, now), thought.plan, turn, asked, ruled));
            }

            if (thought.plan.steps.empty()) {
                return;
            }

            machine.playing.emplace(thought.plan, turn);
            machine.expected = Tried{.after = thought.after, .checksum = thought.checksum};
            machine.shadow.reset();
            return;
        }

        // An item from a crate is planned for without it: the plan takes a
        // crate first.
        const Use use = use_of(match.state(), item.weapon);
        // The first the bench makes comes at the team's next turn.
        if (wh::ids::crafted_weapon(item.weapon) && !can_choose(match.state(), turn.team, item.weapon)) {
            machine.playing.emplace(
                Plan{.steps = {wh::bot::select(Weapon::SKIP_GO), wh::bot::wait(2 * wh::bot::KEY_GAP),
                               wh::bot::tap(wh::controls::Key::SPACE), wh::bot::wait(2 * wh::bot::KEY_GAP)},
                     .words = "skip the turn"},
                turn);
            return;
        }

        if (use != Use::FROM_CRATE && !can_choose(match.state(), turn.team, item.weapon)) {
            std::println("turn {} (team {}): no {} to choose; the turn runs out", turns, turn.team, item.name);
            return;
        }

        const std::vector<RopeAim> catches =
            use == Use::ROPE ? rope_catches(moment_of(match, machine.devices, now), turn) : std::vector<RopeAim>{};
        const std::vector<Plan> plans = plans_for(item.weapon, use, match.state(), turn, catches);
        const auto& manager_turn = match.state().objects.get<wh::sim::Manager>(match.state().objects.root()).turn;
        const auto& team_data = match.state().data.teams;
        const std::size_t index = wh::ids::weapon_index(item.weapon);
        if (plans.empty()) {
            std::println("turn {} (team {}): no {} plan works from here; the turn runs out", turns, turn.team,
                         item.name);
            if (use == Use::FROM_CRATE) {
                std::println("  team flags {:#x} {:#x}; counts {} {}; turn time {} ms, doublings {}, crate shower {}",
                             team_data.teams[0].flags, team_data.teams[1].flags, team_data.inventories[0].counts[index],
                             team_data.inventories[1].counts[index], manager_turn.turn_time_left_ms,
                             manager_turn.turn_time_doublings, manager_turn.crate_shower_started);
            }

            return;
        }

        const auto started = std::chrono::steady_clock::now();
        const Tried best = choose(moment_of(match, machine.devices, now), plans, item.weapon, use, turn);
        const auto took = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        std::println("turn {} (team {}): health {}; {} {} plans in {:.1f} s; {}, value {}{}", turns, turn.team,
                     joined(healths(match.state())), plans.size(), item.name, took, plans[best.plan].words, best.value,
                     best.stopped ? " (its hands stopped early)" : "");
        if (use == Use::BUNGEE) {
            std::println("  {} of the plans hang the worm on the Bungee's line{}", best.hung_plans,
                         best.hung ? ", this one too" : "");
        }

        if (use == Use::FROM_CRATE) {
            std::string held;
            for (const auto& node : match.state().objects) {
                if (const auto* crate = std::get_if<wh::sim::Crate>(&node.kind); crate != nullptr && !node.removed) {
                    held += std::format(
                        " [kind {} weapon {} hidden {} choices {}]", std::to_underlying(crate->block.contents.kind),
                        std::to_underlying(crate->block.contents.weapon),
                        std::to_underlying(crate->block.contents.hidden), crate->block.contents.choice_count);
                }
            }

            std::println(
                "  crates:{}; team flags {:#x} {:#x}; counts {} {}; turn time {} ms, doublings {}, crate "
                "shower {}",
                held, team_data.teams[0].flags, team_data.teams[1].flags, team_data.inventories[0].counts[index],
                team_data.inventories[1].counts[index], manager_turn.turn_time_left_ms,
                manager_turn.turn_time_doublings, manager_turn.crate_shower_started);
        }

        machine.playing.emplace(plans[best.plan], turn);
        machine.expected = best;
        machine.shadow.reset();
        if (trace > 0) {
            machine.shadow = std::make_unique<Rehearsal>(moment_of(match, machine.devices, now));
            machine.shadow_hands.emplace(plans[best.plan], turn);
        }
    };

    // A machine's frame after its step: what an item from a crate does, the
    // round's end, and with --trace the rehearsal beside the match.
    const auto after_step = [&](Machine& machine, std::uint64_t frame) {
        wh::game::Match& match = machine.match;
        const Turn turn = machine.turn;
        // For an item from a crate, the Damage x2 and the Invisibility, each
        // change to what it does, as it happens: the teams' flags (the
        // invisible team's bit 3) and counts of it, the turn time's
        // doublings, the Crate Shower.
        if (const Use traced = use_of(match.state(), item.weapon);
            traced == Use::FROM_CRATE || traced == Use::DOUBLED || item.weapon == Weapon::INVISIBILITY) {
            const auto& manager_turn = match.state().objects.get<wh::sim::Manager>(match.state().objects.root()).turn;
            const std::size_t index = wh::ids::weapon_index(item.weapon);
            const std::array<std::int64_t, 7> effects{match.state().data.teams.teams[0].flags,
                                                      match.state().data.teams.teams[1].flags,
                                                      match.state().data.teams.inventories[0].counts[index],
                                                      match.state().data.teams.inventories[1].counts[index],
                                                      manager_turn.turn_time_doublings,
                                                      manager_turn.crate_shower_started,
                                                      manager_turn.turn_time_left_ms / 1000};
            const auto& last = machine.last_effects;
            if (effects[0] != last[0] || effects[1] != last[1] || effects[2] != last[2] || effects[3] != last[3] ||
                effects[4] != last[4] || effects[5] != last[5] || (effects[4] != 0 && effects[6] > last[6])) {
                std::println(
                    "  frame {} (team {}{}): flags {:#x} {:#x}; counts {} {}; doublings {}, crate shower {}, "
                    "turn time left {} s",
                    frame, turn.team,
                    match.state().setup.network
                        ? std::format(", machine {}", static_cast<int>(match.state().settings.local_player))
                        : std::string(),
                    effects[0], effects[1], effects[2], effects[3], effects[4], effects[5], effects[6]);
            }

            machine.last_effects = effects;
        }

        // The turn that ends the round is compared as its end begins.
        if (machine.expected && round_over(match.state())) {
            const bool agrees = (app_bot(machine, machine.reported.team) ||
                                 wh::sim::match_checksum(match.state()) == machine.expected->checksum) &&
                                healths(match.state()) == machine.expected->after;
            ++(agrees ? same : differ);
            watch_worms(machine);
            std::println("  health as the round ends: meant {}, was {}; the match {}; {}{}",
                         joined(machine.expected->after), joined(healths(match.state())),
                         agrees ? "as rehearsed" : "differs <--", kills_of(machine, machine.reported.team),
                         allies_said(machine));
            machine.expected.reset();
            machine.playing.reset();
        }

        if (machine.shadow && machine.shadow_hands) {
            machine.shadow->frame(*machine.shadow_hands);
            if (wh::sim::match_checksum(machine.shadow->state()) != wh::sim::match_checksum(match.state())) {
                std::println(
                    "  frame {} (step {}): the match parts from its rehearsal here; the rehearsal's step took{}", frame,
                    match.steps(), machine.shadow->last_step());
                if (turn.team != 0) {
                    std::println("  (worm state {} there, {} here)",
                                 std::to_underlying(state_of(machine.shadow->state(), turn.team, turn.worm)),
                                 std::to_underlying(state_of(match.state(), turn.team, turn.worm)));
                }

                machine.shadow.reset();
            }
        }

        if (machine.playing && turns == 1 && trace > 0 && turn.team != 0) {
            --trace;
            const wh::controls::Cursor& cursor = match.input()->cursor();
            std::println("  frame {}: step {}, in hand {}, cursor {} {}, aims with cursor {}, worm state {}", frame,
                         machine.playing->at(), std::to_underlying(weapon_of(match.state(), turn.team)), cursor.x >> 16,
                         cursor.y >> 16, match.input()->team(static_cast<std::int32_t>(turn.team)).aims_with_cursor,
                         std::to_underlying(state_of(match.state(), turn.team, turn.worm)));
        }
    };

    const auto all_ended = [&machines] {
        return std::ranges::all_of(machines, [](const auto& machine) { return machine->match.end().has_value(); });
    };

    std::uint64_t turn_began = 0;
    std::uint32_t turns_seen = 0;
    for (std::uint64_t frame = 0; frame < MOST_FRAMES && !all_ended(); ++frame) {
        for (auto& machine : machines) {
            before_keys(*machine);
        }

        if (stopping) {
            break;
        }

        // The app's bot, on its teams' turns, presses the keys the match
        // reads.
        Machine& first = *machines.front();
        const bool bot_turn =
            player && player->act(moment_of(first.match, player->devices(), now), *first.match.input());
        if (const wh::bot::Thought* thought = player ? player->thought() : nullptr;
            thought != nullptr && thought_shown != turns) {
            thought_shown = turns;
            std::println("  thought: {} plans, {} frames; {}: {}, value {}", thought->plans_tried, thought->frames,
                         item_name(thought->weapon), thought->plan.words, thought->value);
            first.expected = Tried{.after = thought->after, .checksum = thought->checksum};
        }

        for (auto& machine : machines) {
            if (machine->playing && !(bot_turn && machine == machines.front())) {
                machine->playing->act(machine->match.state(), *machine->match.input(), machine->devices);
            }
        }

        now = display_hz > 0 ? ((frame + 1) * MS_A_SECOND) / display_hz : now + FRAME_MS;
        for (auto& machine : machines) {
            const bool bots = bot_turn && machine == machines.front();
            machine->match.advance(now, bots ? player->devices() : machine->devices);
        }

        // While the bot thinks the match runs on in real time, as in the app.
        if (player && player->thinking()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<std::int64_t>(MS_A_SECOND / display_hz)));
        }

        for (auto& machine : machines) {
            after_step(*machine, frame);
        }

        // A turn that has not ended after so long never will: what still moves
        // says why.
        if (std::exchange(turns_seen, turns) != turns) {
            turn_began = frame;
        } else if (frame - turn_began > LONGEST_TURN) {
            std::println("the match hangs after turn {}:{}", turns, still_moving(first.match.state()));
            break;
        }

        for (std::size_t slot = 0; online != 0 && slot < machines.size(); ++slot) {
            const wh::game::Match& match = machines.at(slot)->match;
            checksums.at(slot).try_emplace(match.steps(), wh::sim::match_checksum(match.state()));
        }
    }

    std::println("the match stopped after {} steps: {}; {} turns played as rehearsed, {} not",
                 machines.front()->match.steps(), all_ended() ? "its round ended" : "the bot stopped", same, differ);
    if (online != 0) {
        std::size_t compared = 0;
        std::size_t unlike = 0;
        for (const auto& [step, checksum] : checksums.front()) {
            if (const auto other = checksums.back().find(step); other != checksums.back().end()) {
                ++compared;
                unlike += other->second == checksum ? 0U : 1U;
            }
        }

        std::println("the machines' matches compared at {} steps: {} differ", compared, unlike);
    }

    if (any_arsenal) {
        // The side with more worms left wins, or on a tie the one with more
        // health.
        const wh::sim::MatchState& state = machines.front()->match.state();
        const std::vector<std::int32_t> alive = wh::bot::alive_worms(state);
        const std::vector<std::int32_t> health = healths(state);
        std::map<std::size_t, std::pair<std::int32_t, std::int32_t>> sides;
        std::map<std::size_t, std::string> names;
        for (std::size_t team = 0; team < alive.size(); ++team) {
            const std::size_t side = wh::bot::side_of(state, static_cast<std::uint32_t>(team + 1));
            sides[side].first += alive[team];
            sides[side].second += health[team];
            names[side] += std::format("{}{}", names[side].empty() ? "" : " and ", team + 1);
        }

        const auto best = std::ranges::max_element(sides, {}, [](const auto& side) { return side.second; });
        const auto level =
            std::ranges::count_if(sides, [&best](const auto& side) { return side.second == best->second; });
        std::println("result: worms {}, health {}; {}", joined(alive), joined(health),
                     level > 1                      ? std::string("a draw")
                     : sides.size() == alive.size() ? std::format("team {} wins", names[best->first])
                                                    : std::format("teams {} win", names[best->first]));
    }

    if (asked.any()) {
        std::println("rules: {} turns, {} took a crate, {} attacked, {} of them hurting an enemy, {} broke a rule",
                     ruled.turns, ruled.took_crate, ruled.attacks, ruled.hurt, ruled.broken);
    }

    for (auto& machine : machines) {
        auto saved = machine->match.save_recording();
        if (!saved) {
            std::println(stderr, "the recording isn't saved: {}", saved.error());
            return 1;
        }

        std::println("saved as {}", saved->has_value() ? saved->value().name : std::string("nothing"));
    }

    return 0;
}
