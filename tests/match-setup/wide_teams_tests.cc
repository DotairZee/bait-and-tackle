// SPDX-License-Identifier: GPL-3.0-or-later
// wh::match_setup's wide teams: a recording's teams past WA.exe's six slots
// and six colours, after the last field of its header that WA.exe has.
#include <wh/ids/teams.hh>
#include <wh/match_setup/replay_request.hh>
#include <wh/match_setup/wide_teams.hh>
#include <wh/protocol/wagame.hh>
#include <wh/protocol/wagame_header.hh>
#include <wh/sim/setup/match_request.hh>
#include <wh/sim/setup/setup_stop.hh>
#include <wh/sim/state/settings.hh>

#include <support/builtin_schemes_program.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <variant>
#include <vector>

namespace wagame = wh::protocol::wagame;
using wh::ids::MOST_TEAMS;
using wh::ids::WA_TEAMS;
using wh::match_setup::past_wa_header;
using wh::match_setup::teams_of;
using wh::match_setup::trailing_parts;
using wh::match_setup::WideTeamsRead;
using wh::sim::setup::MatchRequest;

namespace {

constexpr std::uint32_t CREATED = 1234;

// A Bait & Tackle match of `teams` teams, each in the colour of its slot.
MatchRequest match_of(std::size_t teams) {
    MatchRequest request;
    request.logic_version = 500;
    request.scheme = wh::assets::test::made_builtin_schemes().load(2).bytes;
    request.builtin_scheme = 2;
    request.bt.on = true;
    for (std::size_t slot = 0; slot < teams; ++slot) {
        wh::sim::setup::TeamChoice& team = request.teams.at(slot).emplace();
        team.name = std::vector<std::uint8_t>{static_cast<std::uint8_t>('A' + slot)};
        team.worm_names.fill(std::vector<std::uint8_t>{'W'});
        team.alliance = static_cast<std::int8_t>(slot);
        team.worm_count = 8;
    }

    return request;
}

// The header as a file's bytes give it back.
wagame::Header through_file(const wagame::Header& header) {
    const auto written = wagame::write_header(header);
    REQUIRE(written.has_value());
    const auto read = wagame::parse_header(written.value(), 20);
    REQUIRE(read.has_value());
    return read.value();
}

std::expected<MatchRequest, wh::sim::setup::SetupStop> request_of(const wagame::Header& header) {
    return wh::match_setup::request_from_header(header, {}, wh::assets::test::made_builtin_schemes());
}

// The wide teams' bytes in a header of ten teams without an order of
// alliances: the version, ten colours, the order's five, and the size of the
// added teams' header.
constexpr std::size_t COLOURS_AT = 1;
constexpr std::size_t MODE_AT = COLOURS_AT + MOST_TEAMS;
constexpr std::size_t LEAD_AT = MODE_AT + 2;
constexpr std::size_t SELECT_AT = LEAD_AT + 1;
constexpr std::size_t ENTRIES_AT = SELECT_AT + 1;
constexpr std::size_t ADDED_AT = ENTRIES_AT + 1;

// A header whose trailing bytes are the wide teams' alone, to damage.
wagame::Header bare_header(std::size_t teams) {
    MatchRequest request = match_of(teams);
    wagame::Header header = wh::match_setup::header_from_request(request, CREATED);
    const auto own = trailing_parts(header).own;
    header.trailing.erase(header.trailing.begin(), header.trailing.begin() + static_cast<std::ptrdiff_t>(own.size()));
    REQUIRE(trailing_parts(header).read == WideTeamsRead::HELD);
    return header;
}

// The four bytes that end the trailing bytes' size field, before the mark.
void set_size(wagame::Header& header, std::size_t size) {
    header.trailing.at(header.trailing.size() - 8) = static_cast<std::uint8_t>(size & 0xFFU);
    header.trailing.at(header.trailing.size() - 7) = static_cast<std::uint8_t>((size >> 8U) & 0xFFU);
}

// Takes the added teams' header and its size out, up to the bytes' own size.
void cut_added(wagame::Header& header) {
    constexpr std::ptrdiff_t FOOTER = 8;
    header.trailing.erase(header.trailing.begin() + static_cast<std::ptrdiff_t>(ADDED_AT),
                          header.trailing.end() - FOOTER);
}

// A team's alliance, worms and name; nothing for a slot without a team.
template <typename Team>
std::optional<std::int32_t> alliance_of(const std::optional<Team>& team) {
    return team ? std::optional<std::int32_t>(team->alliance) : std::nullopt;
}

template <typename Team>
std::int32_t worms_of(const std::optional<Team>& team) {
    return team ? team->worm_count : 0;
}

template <typename Team>
auto name_of(const std::optional<Team>& team) {
    return team ? std::optional(team->name) : std::nullopt;
}

}  // namespace

TEST_CASE("a header WA.exe has room for has no wide teams", "[wide teams]") {
    const wagame::Header header = wh::match_setup::header_from_request(match_of(WA_TEAMS), CREATED);
    CHECK_FALSE(past_wa_header(teams_of(header)));
    const auto parts = trailing_parts(header);
    CHECK(parts.read == WideTeamsRead::NONE);
    CHECK(parts.own.size() == header.trailing.size());
    CHECK(std::ranges::count_if(teams_of(header), [](const auto& team) { return team.has_value(); }) == 6);
}

TEST_CASE("ten teams go through a recording's header and come back the same request", "[wide teams]") {
    MatchRequest request = match_of(MOST_TEAMS);
    request.alliances.mode = 2;
    request.alliances.lead = 9;
    request.alliances.worm_select = wh::sim::WormSelect::RANDOM;
    for (std::size_t alliance = 0; alliance < MOST_TEAMS; ++alliance) {
        auto& entry = request.alliances.entries.emplace_back();
        entry.first_team = static_cast<std::int8_t>(alliance % 2);
        if (alliance == 9) {
            entry.stocked_weapons.emplace().fill(7);
        }
    }

    const wagame::Header header = through_file(wh::match_setup::header_from_request(request, CREATED));
    // WA.exe's own six slots hold only its own colours.
    for (std::size_t slot = 0; slot < header.teams.size(); ++slot) {
        CHECK(alliance_of(header.teams.at(slot)) == static_cast<std::int32_t>(slot));
    }

    CHECK(past_wa_header(teams_of(header)));
    const auto read = request_of(header);
    REQUIRE(read.has_value());
    // The recording names every kind's row, those the choice left out too.
    auto played = request.bt;
    played.rows = wh::sim::setup::bt_starting_rows();
    CHECK(read->bt == played);
    CHECK(read->alliances == request.alliances);
    for (std::size_t slot = 0; slot < MOST_TEAMS; ++slot) {
        REQUIRE(read->teams.at(slot).has_value());
        CHECK(alliance_of(read->teams.at(slot)) == static_cast<std::int32_t>(slot));
        CHECK(worms_of(read->teams.at(slot)) == 8);
        CHECK(name_of(read->teams.at(slot)) == name_of(request.teams.at(slot)));
    }

    // Written again, it is the same header.
    CHECK(wh::match_setup::header_from_request(*read, CREATED).trailing == header.trailing);
}

TEST_CASE("two teams, one in an added colour, keep their colours in a recording", "[wide teams]") {
    MatchRequest request = match_of(2);
    if (auto& team = request.teams[1]) {
        team->alliance = 8;
    }

    const wagame::Header header = through_file(wh::match_setup::header_from_request(request, CREATED));
    CHECK(alliance_of(header.teams[1]) == 2);
    const auto read = request_of(header);
    REQUIRE(read.has_value());
    CHECK(alliance_of(read->teams[1]) == 8);
    CHECK_FALSE(read->teams[2].has_value());
    CHECK_FALSE(read->alliances.worm_select.has_value());
}

TEST_CASE("wide teams that don't read stop the request", "[wide teams]") {
    const wagame::Header whole = bare_header(MOST_TEAMS);
    const std::size_t held = whole.trailing.size() - 8;
    const auto damaged = [](const wagame::Header& header) {
        CHECK(trailing_parts(header).read == WideTeamsRead::DAMAGED);
        // The six slots WA.exe reads are what is left to show.
        CHECK(std::ranges::count_if(teams_of(header), [](const auto& team) { return team.has_value(); }) == 6);
        const auto read = request_of(header);
        REQUIRE_FALSE(read.has_value());
        CHECK(read.error().blocker == wh::sim::setup::SetupBlocker::REFUSED_BY_WA);
    };
    const auto with_byte = [&whole](std::size_t at, std::uint8_t value) {
        wagame::Header header = whole;
        header.trailing.at(at) = value;
        return header;
    };

    // A size past the bytes, or too short for the fixed ones.
    wagame::Header sized = whole;
    set_size(sized, held + 1);
    damaged(sized);
    set_size(sized, 3);
    damaged(sized);
    // Another version; a colour out of range; one of a slot without a team,
    // and none for a slot with one.
    damaged(with_byte(0, 2));
    damaged(with_byte(COLOURS_AT, 10));
    damaged(with_byte(COLOURS_AT, 0xFE));
    damaged(with_byte(COLOURS_AT + 9, 0xFF));
    // An order whose lead, choice of worms or count is none a match has.
    damaged(with_byte(LEAD_AT, 0xFF));
    damaged(with_byte(SELECT_AT, 3));
    damaged(with_byte(ENTRIES_AT, 11));
    damaged(with_byte(ENTRIES_AT, 1));
    // The added teams' header longer than the bytes, or not a header.
    damaged(with_byte(ADDED_AT, static_cast<std::uint8_t>(whole.trailing.at(ADDED_AT) + 1U)));
    damaged(with_byte(ADDED_AT + 4, 0xFF));
    wagame::Header headless = whole;
    cut_added(headless);
    set_size(headless, ADDED_AT);
    damaged(headless);
    // An order that ends in the middle of an alliance.
    wagame::Header cut = whole;
    cut.trailing.at(ENTRIES_AT) = 1;
    cut_added(cut);
    set_size(cut, ADDED_AT);
    damaged(cut);
    cut.trailing.insert(cut.trailing.begin() + ADDED_AT, {std::uint8_t{0}, std::uint8_t{1}});
    set_size(cut, ADDED_AT + 2);
    damaged(cut);
    // An alliance that begins with a team the match hasn't, and a lead past
    // the last alliance.
    cut.trailing.at(ADDED_AT) = MOST_TEAMS;
    cut.trailing.at(ADDED_AT + 1) = 0;
    damaged(cut);
    cut.trailing.at(ADDED_AT) = 0;
    cut.trailing.at(LEAD_AT) = 1;
    damaged(cut);
}
