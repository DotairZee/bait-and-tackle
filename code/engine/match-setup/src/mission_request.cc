// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/match_setup/mission_request.hh>

#include <wh/assets/game_files/scheme.hh>
#include <wh/ids/teams.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/setup/mission_choice.hh>
#include <wh/sim/setup/prepare_settings.hh>
#include <wh/sim/state/mission_script.hh>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace wh::match_setup {

namespace {

namespace setup = sim::setup;

// What WA.exe gives a computer team.
constexpr std::string_view COMPUTER_FANFARE = "scifisynth.wav";
constexpr std::size_t NAME_LENGTH = 16;
// The two kinds a training lesson takes away from alliance 0.
constexpr std::array<ids::Weapon, 2> TRAINING_REMOVED{ids::Weapon::SKIP_GO, ids::Weapon::SURRENDER};

std::vector<std::uint8_t> bytes_of(std::string_view text, std::size_t limit) {
    const std::string_view kept = text.substr(0, std::min(text.size(), limit));
    std::vector<std::uint8_t> bytes(kept.size());
    std::ranges::transform(kept, bytes.begin(), [](char byte) { return static_cast<std::uint8_t>(byte); });
    return bytes;
}

template <typename T>
sim::ScriptPayload record_bytes(const T& layout) {
    sim::ScriptPayload payload{};
    const auto bytes = std::bit_cast<std::array<std::uint8_t, sizeof(T)>>(layout);
    std::ranges::copy(bytes, payload.begin());
    return payload;
}

std::int32_t flag(bool value) { return value ? 1 : 0; }

// A queue entry's record payload, as WA.exe fills it from the file's keys
// (missions.md, section 5.5).
sim::ScriptPayload record_payload(const assets::QueuePayload& payload, const std::string& text) {
    if (const auto* object = std::get_if<assets::PlaceObject>(&payload)) {
        return record_bytes(sim::ScriptObject{.x = object->x, .y = object->y, .on_ground = object->on_ground});
    }

    if (const auto* weapon = std::get_if<assets::PlaceWeaponCrate>(&payload)) {
        return record_bytes(sim::ScriptWeaponCrate{.bonus_points = weapon->bonus.points,
                                                   .bonus_turn_extension = weapon->bonus.turn_extension,
                                                   .x = weapon->x,
                                                   .y = weapon->y,
                                                   .weapon = weapon->contents,
                                                   .ammo = weapon->ammo,
                                                   .on_ground = flag(weapon->on_ground),
                                                   .marked = flag(weapon->marked),
                                                   .vital = flag(weapon->vital)});
    }

    if (const auto* health = std::get_if<assets::PlaceHealthCrate>(&payload)) {
        return record_bytes(sim::ScriptHealthCrate{.bonus_points = health->bonus.points,
                                                   .bonus_turn_extension = health->bonus.turn_extension,
                                                   .x = health->x,
                                                   .y = health->y,
                                                   .health = health->health,
                                                   .on_ground = flag(health->on_ground),
                                                   .marked = flag(health->marked),
                                                   .vital = flag(health->vital)});
    }

    if (const auto* target = std::get_if<assets::PlaceTarget>(&payload)) {
        return record_bytes(sim::ScriptTarget{.bonus_points = target->bonus.points,
                                              .bonus_turn_extension = target->bonus.turn_extension,
                                              .x = target->x,
                                              .y = target->y,
                                              .target_type = static_cast<std::int32_t>(target->target_type),
                                              .fall_speed = target->fall_speed,
                                              .fuse_seconds = 0,
                                              .on_ground = flag(target->on_ground),
                                              .marked = flag(target->marked),
                                              .vital = flag(target->vital)});
    }

    if (std::holds_alternative<assets::ShowText>(payload)) {
        sim::ScriptPayload line{};
        std::ranges::copy(bytes_of(text, sim::SCRIPT_PAYLOAD_SIZE - 1), line.begin());
        return line;
    }

    if (const auto* jump = std::get_if<assets::JumpToTurn>(&payload)) {
        return record_bytes(sim::ScriptTurn{.turn = jump->turn});
    }

    return {};
}

sim::ScriptCode code_of(assets::EventCode code) { return static_cast<sim::ScriptCode>(std::to_underlying(code)); }

setup::TeamChoice computer_team(const assets::CpuTeam& cpu, const MissionChoices& choices) {
    setup::TeamChoice team{};
    team.player = static_cast<std::int8_t>(-static_cast<std::int32_t>(cpu.skill));
    team.alliance = static_cast<std::int8_t>(cpu.alliance);
    team.name = bytes_of(choices.text(cpu.name), NAME_LENGTH);
    team.speech_from_data_root = true;
    team.speech_bank = bytes_of(cpu.sound_bank.value_or(choices.speech_bank), SIZE_MAX);
    team.fanfare = bytes_of(COMPUTER_FANFARE, SIZE_MAX);
    team.worm_count = static_cast<std::int8_t>(cpu.worm_count);
    team.passive = cpu.mission_vital ? 1 : 0;
    team.gravestone = -1;
    // From logic version 10 every name is a counted string.
    team.worm_names.fill(std::vector<std::uint8_t>{});

    for (std::size_t worm = 0; worm < cpu.worm_names.size() && worm < team.worm_names.size(); ++worm) {
        team.worm_names[worm] = bytes_of(choices.text(cpu.worm_names[worm]), NAME_LENGTH);
    }

    return team;
}

void put_worms(sim::RosterRecord& roster, std::span<const assets::MissionWorm> worms) {
    for (std::size_t index = 0; index < worms.size() && index < roster.worms.size(); ++index) {
        const assets::MissionWorm& file = worms[index];
        sim::RosterWorm& worm = roster.worms[index];
        worm.health = file.energy;
        worm.poison = file.disease_points;
        worm.artillery = file.artillery_mode;
        worm.has_start = file.place_worm;
        // A worm the file does not place keeps no place, as the header
        // carries none for it.
        worm.start_x = file.place_worm != 0 ? file.x : 0;
        worm.start_y = file.place_worm != 0 ? file.y : 0;
        worm.must_survive = file.vital;
        worm.computer_weapon[0] = static_cast<std::uint8_t>(std::to_underlying(file.fixed_weapon));
        worm.action_radius = file.action_radius;
    }
}

void put_weapons(sim::AllianceRow& row, const assets::TeamWeapons& weapons) {
    std::array<std::uint16_t, ids::WEAPON_COUNT> ammo{};
    std::array<std::uint16_t, ids::WEAPON_COUNT> delays{};
    std::ranges::transform(row.ammo, ammo.begin(),
                           [](std::int16_t value) { return static_cast<std::uint16_t>(value); });
    std::ranges::transform(row.delays, delays.begin(),
                           [](std::int16_t value) { return static_cast<std::uint16_t>(value); });
    assets::apply_team_weapons(weapons, ammo, delays);
    std::ranges::transform(ammo, row.ammo.begin(),
                           [](std::uint16_t value) { return static_cast<std::int16_t>(value); });
    std::ranges::transform(delays, row.delays.begin(),
                           [](std::uint16_t value) { return static_cast<std::int16_t>(value); });
}

// 5.4: the file's settings straight into the block.
void put_overrides(sim::SettingsBlock& settings, const assets::MissionOverrides& overrides) {
    settings.fall_damage = overrides.fall_damage;
    settings.water_rise_per_turn = overrides.water_rise_per_turn;
    settings.sudden_death_health_drop = static_cast<std::int16_t>(overrides.sudden_death_health_drop);
    settings.girder_reach = overrides.girder_radius;

    if (overrides.wind) {
        settings.fixed_wind = *overrides.wind < 0 ? 1 : 0;
        settings.max_wind =
            *overrides.wind < 0 ? static_cast<std::int16_t>(overrides.fixed_wind) : std::int16_t{*overrides.wind};
    }

    if (overrides.friction_percent) {
        settings.friction_percent = *overrides.friction_percent;
        settings.entity_friction = static_cast<std::int32_t>(overrides.entity_friction().value_or(0));
        settings.friction_from_percent = 1;
    }

    settings.indestructible_border = overrides.roof_without_border;
    settings.indestructible_terrain = overrides.indestructible_land;
    settings.match_seed = overrides.random_seed.value_or(settings.match_seed);
    settings.first_alliance = static_cast<std::int8_t>(overrides.first_alliance);
    settings.win_condition = static_cast<sim::WinCondition>(overrides.win_rule());
    settings.unused_16 = std::bit_cast<std::array<std::uint8_t, 4>>(overrides.winning_condition);
    settings.shots_keep_turn = overrides.shots_keep_turn;
    settings.hurt_keeps_turn = overrides.hurt_keeps_turn;
    settings.round_ends_with_turn = overrides.round_ends_with_turn;
    settings.drop_excludes_super_sheep = overrides.sheep_heaven;
    settings.hud_lowered = overrides.score;
    settings.super_weapons_available = 1;
    settings.timer_waits_for_worm = overrides.timer_waits_for_worm;
}

void put_queues(setup::MissionChoice& mission, const MissionChoices& choices) {
    const assets::MissionFile& file = choices.file;
    mission.events.clear();
    mission.steps.clear();

    for (const assets::QueueEntry& entry : file.events) {
        std::string text;
        if (const auto* show = std::get_if<assets::ShowText>(&entry.payload)) {
            text = assets::event_text(choices.text(show->text));
        }

        mission.events.push_back(
            {.turn = entry.turn, .code = code_of(entry.code), .payload = record_payload(entry.payload, text)});
    }

    for (const assets::QueueEntry& entry : file.sequence) {
        std::string text;
        if (const auto* show = std::get_if<assets::ShowText>(&entry.payload)) {
            text = choices.text(show->text);
            // A step whose line is 128 characters or more is dropped.
            if (text.size() >= assets::SEQUENCE_TEXT_LIMIT) {
                continue;
            }
        }

        mission.steps.push_back({.code = code_of(entry.code), .payload = record_payload(entry.payload, text)});
    }
}

}  // namespace

std::expected<LiveRequest, setup::SetupStop> mission_request(const MissionChoices& choices,
                                                             const assets::BuiltinSchemes& builtins) {
    const assets::MissionFile& file = choices.file;
    // The player plays a mission's own team: a computer team can't.
    if (choices.human.team.lobby_player() < 0) {
        return std::unexpected(setup::SetupStop{setup::SetupBlocker::COMPUTER_TEAM, "a computer team"});
    }

    // The offline screen's match first: the missions' scheme, the player's
    // team for alliance 0 and the computer teams.
    LiveChoices live;
    const assets::SchemeBody scheme = assets::mission_scheme(builtins, file);
    std::ranges::copy(scheme.bytes, live.scheme.begin());
    live.builtin_scheme = static_cast<std::int8_t>(assets::MISSION_SCHEME_INDEX);
    live.rolling_seed = choices.rolling_seed;
    live.host = choices.host;
    LiveTeam human = choices.human;
    human.alliance = 0;
    human.worm_count = static_cast<std::int8_t>(file.human_worm_count);
    human.handicap = 0;
    live.teams.push_back(human);
    // A placeholder map; the mission's is set below.
    live.named_map = std::string();

    // One team and a named map, which the offline setup always takes.
    LiveRequest offline = live_request(live, builtins).value();
    setup::MatchRequest& request = offline.request;

    for (std::size_t team = 0; team < file.cpu_teams.size() && team + 1 < ids::WA_TEAMS; ++team) {
        request.teams[team + 1] = computer_team(file.cpu_teams[team], choices);
    }

    request.map = {.descriptor_kind =
                       choices.kind == assets::MissionKind::TRAINING ? sim::MapKind::NUMBER_4 : sim::MapKind::NUMBER_3,
                   .seed = choices.rolling_seed,
                   .number = file.description_name,
                   .name = {}};

    auto prepared = setup::prepare_settings(request);
    if (!prepared) {
        return std::unexpected(prepared.error());
    }

    sim::SettingsBlock& settings = prepared->settings;
    // 5.3: the front end's menus.
    settings.menu_without_draw = 1;
    settings.menu_without_sudden_death = 1;
    settings.menu_without_wins = 1;
    put_overrides(settings, file.overrides);

    // 5.7 and 5.8, by the roster's alliance numbers.
    put_worms(settings.roster[0], file.human_worms);
    put_weapons(settings.alliances[file.human_weapons.alliance], file.human_weapons);

    if (file.training_removes_skip_and_surrender) {
        for (const ids::Weapon kind : TRAINING_REMOVED) {
            settings.alliances[0].ammo[static_cast<std::size_t>(std::to_underlying(kind))] = 0;
        }
    }

    for (std::size_t team = 0; team < file.cpu_teams.size() && team + 1 < ids::WA_TEAMS; ++team) {
        sim::RosterRecord& roster = settings.roster[team + 1];
        put_worms(roster, file.cpu_teams[team].worms);
        put_weapons(settings.alliances[file.cpu_teams[team].weapons.alliance], file.cpu_teams[team].weapons);
    }

    // Each alliance's opening team is the first.
    for (sim::AllianceRow& row : settings.alliances) {
        row.opening_team = 0;
    }

    setup::MissionChoice mission = setup::mission_of(settings);
    put_queues(mission, choices);

    // The match itself sets up from the choice, as its replay will.
    request.mission = std::move(mission);
    request.scheme = {};
    const auto extended = assets::default_extended_options();
    std::ranges::copy(extended, request.scheme.begin() + assets::SCHEME_EXTENDED_OFFSET);
    request.builtin_scheme = -1;
    request.builtin_resource.clear();
    request.alliances = {};
    offline.land = assets::NumberedMap{.training = choices.kind == assets::MissionKind::TRAINING,
                                       .number = file.description_name,
                                       .picture = {},
                                       .rolling_seed = 0,
                                       .cavern = false};
    return offline;
}

}  // namespace wh::match_setup
