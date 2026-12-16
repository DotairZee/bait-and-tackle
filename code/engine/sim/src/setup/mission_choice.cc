// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/sim/setup/mission_choice.hh>

#include <setup/block_bytes.hh>

#include <wh/sim/setup/pre_match.hh>
#include <wh/sim/setup/scheme_expansion.hh>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>

namespace wh::sim::setup {

namespace {

// A roster worm's bytes the mission sets beyond its named fields: the
// computer's weapon at the first, its action radius at the fifth and sixth.
constexpr std::size_t FIXED_WEAPON_BYTE = 0;
constexpr std::size_t ACTION_RADIUS_BYTE = 4;
constexpr std::size_t PARTICIPANT_NAME_LENGTH = 16;
constexpr std::size_t MAX_PARTICIPANTS = 13;

// The friction the setup keeps beside its percentage: (percent << 16) / 100,
// unsigned, rounded down.
constexpr std::uint32_t FRICTION_ONE = 0x10000;
constexpr std::uint32_t PERCENT = 100;

std::span<std::uint8_t> queue_bytes(SettingsBlock& settings) { return settings.mission_queues; }

void put_worm(RosterWorm& worm, const MissionWormChoice& choice) {
    worm.health = choice.health;
    worm.must_survive = choice.must_survive;
    worm.unused_1[FIXED_WEAPON_BYTE] = choice.fixed_weapon;
    worm.unused_1[ACTION_RADIUS_BYTE] = static_cast<std::uint8_t>(choice.action_radius);
    worm.unused_1[ACTION_RADIUS_BYTE + 1] = static_cast<std::uint8_t>(choice.action_radius >> 8);
    worm.artillery = choice.artillery;
    worm.poison = choice.poison;
    worm.has_start = choice.has_start;
    worm.start_x = choice.start_x;
    worm.start_y = choice.start_y;
}

MissionWormChoice worm_of(const RosterWorm& worm) {
    return {.health = worm.health,
            .must_survive = worm.must_survive,
            .fixed_weapon = worm.unused_1[FIXED_WEAPON_BYTE],
            .action_radius = static_cast<std::uint16_t>(worm.unused_1[ACTION_RADIUS_BYTE] |
                                                        worm.unused_1[ACTION_RADIUS_BYTE + 1] << 8),
            .artillery = worm.artillery,
            .poison = worm.poison,
            .has_start = worm.has_start,
            .start_x = worm.start_x,
            .start_y = worm.start_y};
}

}  // namespace

void apply_mission(const MissionChoice& mission, PreMatch& match) {
    SettingsBlock& settings = match.settings;
    BlockBytes block(settings);
    settings.win_condition = mission.win_condition;
    block.put32(offsetof(SettingsBlock, unused_16),
                static_cast<std::uint32_t>(std::int32_t{mission.winning_condition}));
    settings.match_seed = mission.match_seed;

    const std::size_t participants = std::min(mission.participant_names.size(), MAX_PARTICIPANTS);
    settings.participant_count = static_cast<std::uint8_t>(participants);

    for (std::size_t index = 0; index < participants; ++index) {
        const auto& name = mission.participant_names[index];
        auto& field = settings.participants[index].name;
        std::ranges::fill(field, std::uint8_t{0});
        std::copy_n(name.begin(), std::min(name.size(), PARTICIPANT_NAME_LENGTH), field.begin());
    }

    for (std::size_t team = 0; team < mission.worms.size(); ++team) {
        RosterRecord& roster = settings.roster[team];
        roster.unused_1 = mission.team_bytes[team];

        for (std::size_t worm = 0; worm < roster.worms.size(); ++worm) {
            put_worm(roster.worms[worm], mission.worms[team][worm]);
        }
    }

    settings.first_alliance = mission.first_alliance;
    const std::size_t alliances = std::min<std::size_t>(mission.alliances.size(), settings.alliance_count);

    for (std::size_t alliance = 0; alliance < alliances; ++alliance) {
        AllianceRow& row = settings.alliances[alliance];
        row.opening_team = mission.alliances[alliance].opening_team;
        row.ammo = mission.alliances[alliance].ammo;
        row.delays = mission.alliances[alliance].delays;
    }

    const std::span<std::uint8_t> queues = queue_bytes(settings);
    const std::size_t events = std::min(mission.events.size(), MISSION_QUEUE_LENGTH);
    const std::size_t steps = std::min(mission.steps.size(), MISSION_QUEUE_LENGTH);
    settings.event_queue_count = static_cast<std::uint16_t>(events);
    settings.setup_queue_count = static_cast<std::uint16_t>(steps);

    for (std::size_t index = 0; index < events; ++index) {
        const auto bytes = std::bit_cast<std::array<std::uint8_t, sizeof(MissionEvent)>>(mission.events[index]);
        std::ranges::copy(bytes, queues.begin() + static_cast<std::ptrdiff_t>(index * sizeof(MissionEvent)));
    }

    for (std::size_t index = 0; index < steps; ++index) {
        const auto bytes = std::bit_cast<std::array<std::uint8_t, sizeof(MissionStep)>>(mission.steps[index]);
        std::ranges::copy(
            bytes, queues.begin() + static_cast<std::ptrdiff_t>(MISSION_STEPS_OFFSET + (index * sizeof(MissionStep))));
    }

    settings.fixed_wind = mission.fixed_wind ? 1 : 0;
    settings.max_wind = mission.max_wind;
    settings.friction_percent = mission.friction_percent;
    settings.entity_friction =
        static_cast<std::int32_t>((std::uint32_t{mission.friction_percent} * FRICTION_ONE) / PERCENT);
    settings.friction_from_percent = 1;
    settings.start_wait_seconds = mission.start_wait_seconds;
    settings.lag_wait_seconds = mission.lag_wait_seconds;
    settings.weapon_parameters = mission.weapon_parameters;

    for (std::size_t byte = 0; byte < mission.rules.size(); ++byte) {
        block.put8(MISSION_RULES_OFFSET + byte, mission.rules[byte]);
    }

    apply_compat_overrides(match);
}

MissionChoice mission_of(const SettingsBlock& settings) {
    MissionChoice mission;
    mission.win_condition = settings.win_condition;
    mission.winning_condition = static_cast<std::int8_t>(settings.unused_16[0]);
    mission.match_seed = settings.match_seed;

    for (std::size_t index = 0; index < std::min<std::size_t>(settings.participant_count, MAX_PARTICIPANTS); ++index) {
        const auto& name = settings.participants[index].name;
        const auto end = std::ranges::find(name.begin(), name.begin() + PARTICIPANT_NAME_LENGTH, std::uint8_t{0});
        mission.participant_names.emplace_back(name.begin(), end);
    }

    for (std::size_t team = 0; team < mission.worms.size(); ++team) {
        const RosterRecord& roster = settings.roster[team];
        mission.team_bytes[team] = roster.unused_1;

        for (std::size_t worm = 0; worm < roster.worms.size(); ++worm) {
            mission.worms[team][worm] = worm_of(roster.worms[worm]);
        }
    }

    mission.first_alliance = settings.first_alliance;
    mission.alliances.assign(
        settings.alliances.begin(),
        settings.alliances.begin() + std::min<std::ptrdiff_t>(settings.alliance_count, std::ssize(settings.alliances)));

    const std::span<const std::uint8_t> queues = settings.mission_queues;
    for (std::size_t index = 0; index < std::min<std::size_t>(settings.event_queue_count, MISSION_QUEUE_LENGTH);
         ++index) {
        std::array<std::uint8_t, sizeof(MissionEvent)> bytes{};
        std::ranges::copy(queues.subspan(index * sizeof(MissionEvent), sizeof(MissionEvent)), bytes.begin());
        mission.events.push_back(std::bit_cast<MissionEvent>(bytes));
    }

    for (std::size_t index = 0; index < std::min<std::size_t>(settings.setup_queue_count, MISSION_QUEUE_LENGTH);
         ++index) {
        std::array<std::uint8_t, sizeof(MissionStep)> bytes{};
        std::ranges::copy(queues.subspan(MISSION_STEPS_OFFSET + (index * sizeof(MissionStep)), sizeof(MissionStep)),
                          bytes.begin());
        mission.steps.push_back(std::bit_cast<MissionStep>(bytes));
    }

    mission.fixed_wind = settings.fixed_wind != 0;
    mission.max_wind = settings.max_wind;
    mission.friction_percent = settings.friction_percent;
    mission.start_wait_seconds = settings.start_wait_seconds;
    mission.lag_wait_seconds = settings.lag_wait_seconds;
    mission.weapon_parameters = settings.weapon_parameters;
    const auto bytes = std::as_bytes(std::span(&settings, 1));

    for (std::size_t byte = 0; byte < mission.rules.size(); ++byte) {
        mission.rules[byte] = std::to_integer<std::uint8_t>(bytes[MISSION_RULES_OFFSET + byte]);
    }

    return mission;
}

}  // namespace wh::sim::setup
