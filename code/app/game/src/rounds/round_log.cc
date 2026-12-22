// SPDX-License-Identifier: GPL-3.0-or-later
#include <rounds/round_log.hh>

#include <files/write_failure.hh>

#include <wh/game/rounds/recording_name.hh>
#include <wh/ids/teams.hh>
#include <wh/match_engine/recording.hh>
#include <wh/match_setup/replay_request.hh>
#include <wh/sim/setup/team_choice.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace wh::game {

namespace {

// What WA.exe puts before this machine's player's name.
constexpr std::uint8_t OWN_MARK = '@';

// A team's name as the set-up carries it: a counted name whole, an old raw
// one up to its terminator.
std::vector<std::uint8_t> name_bytes(const sim::setup::TeamChoice::Name& name) {
    if (const auto* counted = std::get_if<std::vector<std::uint8_t>>(&name)) {
        return *counted;
    }

    const auto& raw = std::get<std::array<std::uint8_t, 17>>(name);
    return {raw.begin(), std::ranges::find(raw, std::uint8_t{0})};
}

void add_bot_mark(std::vector<std::uint8_t>& name) {
    for (const char letter : BOT_MARK) {
        name.push_back(static_cast<std::uint8_t>(letter));
    }
}

// The teams a wide match's recording names: every team's name, each with the
// bot's mark, can be longer than a file's name may be.
constexpr std::size_t MOST_TEAMS_NAMED = 4;

// More than WA.exe's six teams, the first few and how many more, with the
// bot's mark when the bot played one of those.
void shorten(std::vector<std::vector<std::uint8_t>>& names, std::span<const std::size_t> bot_teams) {
    if (!ids::wide_match(names.size())) {
        return;
    }

    const std::string more = std::format("{} more teams", names.size() - MOST_TEAMS_NAMED);
    std::vector<std::uint8_t> rest(more.size());
    std::ranges::transform(more, rest.begin(), [](char letter) { return static_cast<std::uint8_t>(letter); });
    if (std::ranges::any_of(bot_teams, [](std::size_t team) { return team >= MOST_TEAMS_NAMED; })) {
        add_bot_mark(rest);
    }

    names.resize(MOST_TEAMS_NAMED);
    names.push_back(std::move(rest));
}

}  // namespace

std::vector<std::vector<std::uint8_t>> RoundLog::participants() const {
    const sim::setup::MatchRequest& request = round_.request;
    std::vector<std::vector<std::uint8_t>> names;
    if (round_.kind != RecordingKind::ONLINE) {
        for (const auto& team : request.teams) {
            if (!team) {
                continue;
            }

            std::vector<std::uint8_t>& name = names.emplace_back(name_bytes(team->name));
            if (std::ranges::contains(round_.bot_teams, names.size() - 1)) {
                add_bot_mark(name);
            }
        }

        shorten(names, round_.bot_teams);
        return names;
    }

    for (std::size_t slot = 0; slot < request.players.size(); ++slot) {
        if (const auto& player = request.players[slot]) {
            std::vector<std::uint8_t>& name = names.emplace_back();
            if (slot == request.local_slot) {
                name.push_back(OWN_MARK);
            }

            name.insert(name.end(), player->name.begin(), std::ranges::find(player->name, std::uint8_t{0}));
            if (slot == request.local_slot && !round_.bot_teams.empty()) {
                add_bot_mark(name);
            }
        }
    }

    return names;
}

std::expected<SavedRecording, std::string> RoundLog::save(const filesystem::GameFolder& folder,
                                                          std::span<const sim::Command> recorded) const {
    // The header carries the time the recording started, as time() counts it.
    const auto header = match_setup::header_from_request(round_.request, static_cast<std::uint32_t>(round_.started));
    const auto bytes = match_engine::write_recording(header, round_.map_block, recorded);
    if (!bytes) {
        return std::unexpected("the round's commands don't make a recording");
    }

    // The first round's name has no round in it until a second is played;
    // the later ones count from 2.
    // A Bait & Tackle match's recording takes its own extension.
    const auto names = participants();
    const std::string_view extension = round_.request.bt.on ? BT_EXTENSION : WA_EXTENSION;
    SavedRecording saved{.name = recording_name(round_.started, round_.kind, names,
                                                round_.before == 0 ? 0 : round_.before + 1, extension),
                         .first_round_name = {}};
    if (round_.before == 0) {
        saved.first_round_name = recording_name(round_.started, round_.kind, names, 1, extension);
    }

    const std::optional<std::string> narrow = filesystem::narrow_file_name(saved.name);
    if (!narrow) {
        return std::unexpected(std::format("the system can't name a file \"{}\"", saved.name));
    }

    if (const auto written = folder.save(std::format("{}\\{}", RECORDINGS_FOLDER, *narrow), *bytes); !written) {
        return std::unexpected(write_failure(saved.name, "written", written.error()));
    }

    return saved;
}

}  // namespace wh::game
