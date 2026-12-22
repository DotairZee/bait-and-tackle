// SPDX-License-Identifier: GPL-3.0-or-later
#include <online/lobby_bots.hh>

#include <wh/game/match/match_teams.hh>
#include <wh/protocol/lobby/messages.hh>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>

namespace wh::app {

namespace {

// The lobby's row the host has.
constexpr std::uint8_t HOST_ROW = 0;

// "Robaki", "Robaki and Krety", "Robaki, Krety, and Glisty".
std::string listed(std::span<const std::string> names) {
    std::string text;
    for (std::size_t name = 0; name < names.size(); ++name) {
        const bool last = name + 1 == names.size();
        if (name > 0) {
            text += names.size() > 2 ? ", " : " ";
            text += last ? "and " : "";
        }

        text += names[name];
    }

    return text;
}

// The line that says the bot plays the teams `names`.
std::string bot_plays(std::string_view names) {
    return std::format("/me lets the B&T bot (a computer player) play {}", names);
}

}  // namespace

void LobbyBots::clear() { bots_.clear(); }

void LobbyBots::keep(std::span<const wormnet::LobbyTeamRow> teams, std::string_view host) {
    std::erase_if(bots_, [teams, host](const auto& bot) {
        return std::ranges::none_of(teams, [&bot, host](const wormnet::LobbyTeamRow& team) {
            return team.name == bot.first && team.owner == host;
        });
    });
}

void LobbyBots::step_player(std::string_view name) {
    if (const auto bot = bots_.find(name); bot != bots_.end()) {
        bots_.erase(bot);
        return;
    }

    bots_.emplace(name, BotTeam{});
}

bool LobbyBots::step_level(std::string_view name, match_setup::StepWay way) {
    const auto team = bots_.find(name);
    const bool up = way == match_setup::StepWay::UP;
    if (team == bots_.end() || team->second.level == (up ? game::BotLevel::EXPERT : game::BotLevel::EASY)) {
        return false;
    }

    game::BotLevel& level = team->second.level;
    level = static_cast<game::BotLevel>(static_cast<int>(level) + (up ? 1 : -1));
    return true;
}

bool LobbyBots::step_personality(std::string_view name, match_setup::StepWay way) {
    constexpr int PERSONALITIES = static_cast<int>(game::BotPersonality::KNOCK_OFF_ARTIST) + 1;

    const auto team = bots_.find(name);
    if (team == bots_.end()) {
        return false;
    }

    game::BotPersonality& personality = team->second.personality;
    const int step = way == match_setup::StepWay::UP ? 1 : PERSONALITIES - 1;
    personality = static_cast<game::BotPersonality>((static_cast<int>(personality) + step) % PERSONALITIES);
    return true;
}

std::optional<BotTeam> LobbyBots::bot(std::string_view name) const {
    const auto team = bots_.find(name);
    return team == bots_.end() ? std::nullopt : std::optional(team->second);
}

std::string LobbyBots::tell(std::string_view name) const {
    return bot(name) ? bot_plays(name) : std::format("/me plays {} again, not the B&T bot", name);
}

std::optional<std::string> LobbyBots::tell_newcomer() const {
    if (bots_.empty()) {
        return std::nullopt;
    }

    std::vector<std::string> names;
    names.reserve(bots_.size());
    for (const auto& [name, team] : bots_) {
        names.push_back(name);
    }

    return bot_plays(listed(names));
}

BotTeams LobbyBots::round_teams(const match_setup::OnlineChoices& choices,
                                std::span<const wormnet::LobbyTeamRow> teams) const {
    namespace team = protocol::lobby::team;

    BotTeams bots;
    std::size_t number = 0;
    for (std::size_t slot = 0; slot < choices.teams.size() && number < bots.size(); ++slot) {
        const auto& chosen = choices.teams.at(slot);
        if (chosen.at(team::ACTIVE) == 0) {
            continue;
        }

        const auto row = std::ranges::find(teams, slot, &wormnet::LobbyTeamRow::slot);
        if (row != teams.end() && chosen.at(team::OWNER) == HOST_ROW) {
            bots.at(number) = bot(row->name);
        }

        ++number;
    }

    return bots;
}

}  // namespace wh::app
