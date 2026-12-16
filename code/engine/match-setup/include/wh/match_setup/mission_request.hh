// SPDX-License-Identifier: GPL-3.0-or-later
// wh::match_setup::mission_request -- the match request of a mission or a
// training lesson started from its .wam file (docs/formats/assets/missions.md,
// section 5): built-in scheme 4 with the file's options, the player's team
// and the file's computer teams, set up as an offline match would be, then
// the file's settings, worms, ammunition and script queues over it.
//
// The request carries the result as its mission choice, the settings a
// mission's replay header holds (header kinds 2 and 3), so the match sets up
// exactly as a replay of it does.
#pragma once
#include <wh/assets/game_files/builtin_schemes.hh>
#include <wh/assets/game_files/mission.hh>
#include <wh/assets/text/language_ids.hh>
#include <wh/match_setup/live_request.hh>
#include <wh/sim/setup/host_switches.hh>
#include <wh/sim/setup/setup_stop.hh>

#include <cstdint>
#include <expected>
#include <functional>
#include <string>

namespace wh::match_setup {

struct MissionChoices {
    assets::MissionKind kind = assets::MissionKind::TRAINING;
    assets::MissionFile file;
    // The player's team from the team store; the file sets its worm count,
    // and it plays for alliance 0.
    LiveTeam human;
    // The language's strings: the computer teams' and worms' names and the
    // script's texts.
    std::function<std::string(assets::LanguageString)> text;
    // The speech bank a computer team without a SoundBank key gets.
    std::string speech_bank = "English";
    // The setup's seed as the match starts; it is also the map's seed.
    std::uint32_t rolling_seed = 0;
    sim::setup::HostSwitches host;
};

// Stops where the offline setup does, and on a human team that the store
// holds as a computer team.
[[nodiscard]] std::expected<LiveRequest, sim::setup::SetupStop> mission_request(const MissionChoices& choices,
                                                                                const assets::BuiltinSchemes& builtins);

}  // namespace wh::match_setup
