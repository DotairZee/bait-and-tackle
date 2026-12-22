// SPDX-License-Identifier: GPL-3.0-or-later
// libFuzzer target for wh::match_setup::trailing_parts: the bytes a recording's
// header keeps past WA.exe's last field. Wide teams that read are ones a match
// has, and written again they read as the same.
#include <wh/ids/teams.hh>
#include <wh/match_setup/wide_teams.hh>
#include <wh/protocol/wagame_header.hh>

#include <cstddef>
#include <cstdint>
#include <exception>
#include <span>
#include <utility>

namespace {

namespace wagame = wh::protocol::wagame;

// The format WORMHEAD writes, which has every field.
constexpr std::uint16_t FORMAT = 20;

void require(bool condition) {
    if (!condition) {
        std::terminate();
    }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const std::span<const std::uint8_t> input(data, size);
    wagame::Header header;
    header.container_format = FORMAT;
    header.teams[0].emplace();
    header.trailing.assign(input.begin(), input.end());

    const auto parts = wh::match_setup::trailing_parts(header);
    require(parts.own.size() <= input.size());
    if (parts.read != wh::match_setup::WideTeamsRead::HELD) {
        return 0;
    }

    for (const auto& team : parts.wide.teams) {
        require(!team || (team->alliance >= 0 && std::cmp_less(team->alliance, wh::ids::TEAM_COLOURS)));
    }

    wagame::Header again;
    again.container_format = FORMAT;
    wh::match_setup::put_wide_teams(again, parts.wide);
    const auto read = wh::match_setup::trailing_parts(again);
    require(read.read == wh::match_setup::WideTeamsRead::HELD);
    require(read.wide.alliances == parts.wide.alliances);
    return 0;
}
