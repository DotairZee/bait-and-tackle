// SPDX-License-Identifier: GPL-3.0-or-later
// The teams the host of a game gave the bot: chosen by name, kept while they
// are the host's and in the lobby, told in the chat, and numbered in a round
// as the match numbers its teams.
#include <match/bot_teams.hh>
#include <online/lobby_bots.hh>

#include <wh/game/match/match_teams.hh>
#include <wh/match_setup/online_request.hh>
#include <wh/match_setup/quick_options.hh>
#include <wh/protocol/lobby/messages.hh>
#include <wh/wormnet/lobby/lobby_rows.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using wh::app::BotTeam;
using wh::app::BotTeams;
using wh::app::LobbyBots;
using wh::game::BotLevel;
using wh::game::BotPersonality;
using wh::match_setup::StepWay;
using wh::wormnet::LobbyTeamRow;

namespace {

LobbyTeamRow row(std::string_view name, std::string_view owner, std::size_t slot) {
    return {.name = std::string(name), .owner = std::string(owner), .worms = 4, .slot = slot};
}

// A slot's team in a round, of the player in row `owner`.
void put_team(wh::match_setup::OnlineChoices& choices, std::size_t slot, std::uint8_t owner) {
    namespace team = wh::protocol::lobby::team;
    choices.teams.at(slot).at(team::OWNER) = owner;
    choices.teams.at(slot).at(team::ACTIVE) = 1;
}

}  // namespace

TEST_CASE("a team given to the bot plays at Medium, its level steps to its ends, and it goes back to the player",
          "[lobby bots]") {
    LobbyBots bots;
    CHECK_FALSE(bots.bot("Robaki").has_value());
    // A team the player plays has no level to step.
    CHECK_FALSE(bots.step_level("Robaki", StepWay::UP));

    bots.step_player("Robaki");
    CHECK(bots.bot("Robaki") == BotTeam{.level = BotLevel::MEDIUM});
    CHECK_FALSE(bots.bot("Krety").has_value());
    CHECK(bots.step_level("Robaki", StepWay::UP));
    CHECK(bots.bot("Robaki") == BotTeam{.level = BotLevel::HARD});
    CHECK(bots.step_level("Robaki", StepWay::UP));
    CHECK(bots.bot("Robaki") == BotTeam{.level = BotLevel::EXPERT});
    CHECK_FALSE(bots.step_level("Robaki", StepWay::UP));
    CHECK(bots.step_level("Robaki", StepWay::DOWN));
    CHECK(bots.step_level("Robaki", StepWay::DOWN));
    CHECK(bots.bot("Robaki") == BotTeam{.level = BotLevel::MEDIUM});
    CHECK(bots.step_level("Robaki", StepWay::DOWN));
    CHECK(bots.bot("Robaki") == BotTeam{.level = BotLevel::EASY});
    CHECK_FALSE(bots.step_level("Robaki", StepWay::DOWN));

    bots.step_player("Robaki");
    CHECK_FALSE(bots.bot("Robaki").has_value());
}

TEST_CASE("a bot team's personality goes round from Balanced, and starts there again once the team is given back",
          "[lobby bots]") {
    LobbyBots bots;
    CHECK_FALSE(bots.step_personality("Robaki", StepWay::UP));
    bots.step_player("Robaki");
    for (const BotPersonality next : {BotPersonality::RECKLESS, BotPersonality::TACTICAL, BotPersonality::VENGEFUL,
                                      BotPersonality::KNOCK_OFF_ARTIST, BotPersonality::BALANCED}) {
        CHECK(bots.step_personality("Robaki", StepWay::UP));
        CHECK(bots.bot("Robaki") == BotTeam{.personality = next});
    }

    CHECK(bots.step_personality("Robaki", StepWay::DOWN));
    CHECK(bots.bot("Robaki") == BotTeam{.personality = BotPersonality::KNOCK_OFF_ARTIST});
    bots.step_player("Robaki");
    bots.step_player("Robaki");
    CHECK(bots.bot("Robaki") == BotTeam{});
}

TEST_CASE("the bot keeps only the host's teams that are in the lobby", "[lobby bots]") {
    LobbyBots bots;
    for (const std::string_view name : {"Robaki", "Krety", "Glisty"}) {
        bots.step_player(name);
    }

    // Krety left, and Glisty is another player's team of that name.
    const std::vector<LobbyTeamRow> teams{row("Robaki", "Ola", 0), row("Glisty", "Ewa", 1)};
    bots.keep(teams, "Ola");
    CHECK(bots.bot("Robaki").has_value());
    CHECK_FALSE(bots.bot("Krety").has_value());
    CHECK_FALSE(bots.bot("Glisty").has_value());

    bots.clear();
    CHECK_FALSE(bots.bot("Robaki").has_value());
}

TEST_CASE("the chat is told which teams the bot plays, and a newcomer only while it plays any", "[lobby bots]") {
    LobbyBots bots;
    CHECK_FALSE(bots.tell_newcomer().has_value());
    bots.step_player("Robaki");
    CHECK(bots.tell("Robaki") == "/me lets the B&T bot (a computer player) play Robaki");
    CHECK(bots.tell_newcomer() == "/me lets the B&T bot (a computer player) play Robaki");
    bots.step_player("Krety");
    CHECK(bots.tell_newcomer() == "/me lets the B&T bot (a computer player) play Krety and Robaki");
    bots.step_player("Glisty");
    CHECK(bots.tell_newcomer() == "/me lets the B&T bot (a computer player) play Glisty, Krety, and Robaki");
    bots.step_player("Robaki");
    CHECK(bots.tell("Robaki") == "/me plays Robaki again, not the B&T bot");
}

TEST_CASE("a round's bot teams are numbered as the match counts its teams, the host's alone", "[lobby bots]") {
    LobbyBots bots;
    bots.step_player("Robaki");
    bots.step_player("Glisty");
    CHECK(bots.step_level("Robaki", StepWay::UP));
    CHECK(bots.step_personality("Robaki", StepWay::UP));

    // Slot 1 is free, so slot 3's team is the match's third.
    wh::match_setup::OnlineChoices choices;
    put_team(choices, 0, 0);
    put_team(choices, 2, 1);
    put_team(choices, 3, 0);
    const std::vector<LobbyTeamRow> teams{row("Krety", "Ola", 0), row("Glisty", "Ewa", 2), row("Robaki", "Ola", 3)};
    BotTeams expected;
    expected.at(2) = BotTeam{.level = BotLevel::HARD, .personality = BotPersonality::RECKLESS};
    CHECK(bots.round_teams(choices, teams) == expected);

    // With no team in the round, none is the bot's.
    CHECK(bots.round_teams({}, teams) == BotTeams{});
}
