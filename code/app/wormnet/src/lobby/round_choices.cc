// SPDX-License-Identifier: GPL-3.0-or-later
#include <lobby/round_choices.hh>

#include <wh/match_setup/bt_rules.hh>
#include <wh/protocol/lobby/messages.hh>
#include <wh/sim/setup/bt_choice.hh>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <span>
#include <string>

namespace wh::wormnet {

// The lobby's tables are copied whole, row by row and slot by slot.
static_assert(protocol::lobby::PLAYER_ROWS == match_setup::ONLINE_PLAYER_ROWS);
static_assert(protocol::lobby::MOST_TEAM_SLOTS == match_setup::ONLINE_TEAM_SLOTS);

namespace {

// The most a host's rules may ask for, so that no host can ask for a match no
// machine could play: the counts a scheme's own byte holds, its Crates bar's
// five steps, as many Sentry Guns as a scheme's mines, and as many shots as
// WA's Minigun fires.
constexpr std::int32_t ENDLESS = -1;
constexpr std::int32_t MOST_STOCK = 127;
constexpr std::int32_t MOST_CRATES = 5;
constexpr std::int32_t MOST_SENTRY_GUNS = 100;
constexpr std::int32_t MOST_RULE_TURNS = 99;
constexpr std::uint8_t MOST_SHOTS = 20;

}  // namespace

sim::setup::BtChoice online_rules(std::span<const std::uint8_t> bytes) {
    sim::setup::BtChoice choice = match_setup::bt_choice_of(bytes);
    choice.sentry_guns_on_land = std::clamp(choice.sentry_guns_on_land, 0, MOST_SENTRY_GUNS);
    choice.sudden_death.turns = std::clamp(choice.sudden_death.turns, 0, MOST_RULE_TURNS);
    if (choice.rows) {
        for (sim::BtWeaponRow& row : *choice.rows) {
            row.ammo = std::clamp(row.ammo, ENDLESS, MOST_STOCK);
            row.delay = std::clamp(row.delay, 0, MOST_STOCK);
            row.crates = std::clamp(row.crates, 0, MOST_CRATES);
        }
    }

    for (std::uint8_t& count : choice.counts) {
        count = std::min(count, MOST_SHOTS);
    }

    return choice;
}

match_setup::OnlineChoices joined_choices(const protocol::lobby::Client& client, std::string_view nick,
                                          bool from_wormnet) {
    match_setup::OnlineChoices choices;
    std::ranges::copy(client.rows(), choices.players.begin());
    for (const protocol::lobby::LobbyTeam& team : client.teams()) {
        choices.teams.at(team.slot) = team.data;
    }

    choices.local_slot = static_cast<std::uint8_t>(client.own_row());
    choices.local_name = std::string(nick);
    choices.scheme = client.scheme();
    choices.builtin_scheme = static_cast<std::int8_t>(client.scheme_builtin());
    choices.map_name = client.map().name;
    choices.map_flag = client.map().flag;
    choices.map_thm = client.map().file;
    if (const auto& start = client.start()) {
        choices.seed = std::bit_cast<std::uint32_t>(start->seed);
        // The client already gave a start without one the lobby's version.
        choices.logic_version = start->logic_version.value_or(client.version());
    }

    choices.bt = online_rules(client.bt_rules());
    choices.from_wormnet = from_wormnet;
    // The blood and rope-knock defaults stay OnlineChoices' own, not the
    // player's settings: the lobby doesn't carry them, and every machine
    // must set the round up alike.
    return choices;
}

match_setup::OnlineChoices hosted_choices(const protocol::lobby::Host& host, std::string_view nick, std::uint32_t seed,
                                          bool from_wormnet) {
    match_setup::OnlineChoices choices;
    std::ranges::copy(host.rows(), choices.players.begin());
    for (const protocol::lobby::LobbyTeam& team : host.teams()) {
        choices.teams.at(team.slot) = team.data;
    }

    choices.local_slot = 0;
    choices.local_name = std::string(nick);
    choices.scheme = host.scheme().body;
    choices.builtin_scheme = static_cast<std::int8_t>(host.scheme().builtin);
    const protocol::lobby::HostedMap& map = host.map();
    if (map.named) {
        choices.map_name = protocol::lobby::map_text(*map.named);
        // The descriptor's last byte, +35 of opcode 32: the flag a player's
        // lobby reads as its map's.
        choices.map_flag = map.named->back() != 0;
    } else {
        choices.map_thm = map.file;
    }

    choices.seed = seed;
    choices.logic_version = host.logic_version();
    choices.bt = online_rules(host.bt_rules());
    choices.from_wormnet = from_wormnet;
    return choices;
}

}  // namespace wh::wormnet
