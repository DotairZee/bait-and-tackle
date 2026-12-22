// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/match_setup/wide_teams.hh>

#include <wh/protocol/bytes.hh>
#include <wh/protocol/wagame.hh>

#include <algorithm>
#include <expected>
#include <ranges>
#include <utility>

namespace wh::match_setup {

namespace {

namespace setup = sim::setup;
namespace wagame = protocol::wagame;

// The bytes, every number least significant byte first: a version byte; each
// team slot's colour, NO_TEAM where there is none; the order of alliances
// (its mode as 16 bits, the lead, how a turn's worm is chosen or
// NO_WORM_SELECT, how many alliances, and for each its first team and a byte
// that is 1 when its stocked weapons follow); the size as 32 bits of a
// recording header whose slots are the teams past the sixth, and that header,
// or 0 when there are none. They end with their size as 32 bits and the mark,
// so they are found from the end whatever comes before them.
constexpr std::uint8_t VERSION = 1;
constexpr std::int8_t NO_TEAM = -1;
constexpr std::uint8_t NO_WORM_SELECT = 0xFF;
constexpr std::array<std::uint8_t, 4> MARK{'B', '&', 'T', 'W'};
constexpr std::size_t WORD = sizeof(std::uint32_t);
constexpr std::size_t FOOTER_SIZE = WORD + MARK.size();
constexpr std::size_t FIXED_SIZE = 1 + ids::MOST_TEAMS + 2 + 1 + 1 + 1;
constexpr std::size_t ADDED_TEAMS = ids::MOST_TEAMS - ids::WA_TEAMS;

using Bytes = std::vector<std::uint8_t>;
using Stock = std::array<std::uint8_t, 0x8E>;

void push_word(Bytes& bytes, std::uint32_t value) {
    std::array<std::uint8_t, WORD> word{};
    protocol::ByteWriter(word).u32(value);
    bytes.insert(bytes.end(), word.begin(), word.end());
}

void push_order(Bytes& bytes, const setup::AllianceChoice& order) {
    std::array<std::uint8_t, sizeof(order.mode)> mode{};
    protocol::ByteWriter(mode).u16(order.mode);
    bytes.insert(bytes.end(), mode.begin(), mode.end());
    bytes.push_back(static_cast<std::uint8_t>(order.lead));
    bytes.push_back(order.worm_select ? std::to_underlying(*order.worm_select) : NO_WORM_SELECT);
    bytes.push_back(static_cast<std::uint8_t>(order.entries.size()));

    for (const setup::AllianceChoice::Entry& entry : order.entries) {
        bytes.push_back(static_cast<std::uint8_t>(entry.first_team));
        bytes.push_back(entry.stocked_weapons ? 1 : 0);
        if (entry.stocked_weapons) {
            bytes.insert(bytes.end(), entry.stocked_weapons->begin(), entry.stocked_weapons->end());
        }
    }
}

// A slot as WA.exe's header takes it: a colour past WA's six is written as one
// of them.
std::optional<wagame::TeamSlot> wa_slot(std::optional<wagame::TeamSlot> team) {
    if (team) {
        team->alliance = static_cast<std::int8_t>(static_cast<std::size_t>(team->alliance) % ids::WA_TEAM_COLOURS);
    }

    return team;
}

// The header that holds the teams past the sixth, as `outer` is written; none
// when there are none.
Bytes added_header(const wagame::Header& outer, const TeamSlots& teams) {
    wagame::Header header = outer;
    header.trailing.clear();
    header.teams = {};
    std::ranges::transform(teams | std::views::drop(ids::WA_TEAMS), header.teams.begin(), wa_slot);
    const bool any = std::ranges::any_of(header.teams, [](const auto& team) { return team.has_value(); });
    return any ? wagame::write_header(header).value_or(Bytes{}) : Bytes{};
}

// The order's bytes, or none when they end first or name what no match has.
std::optional<setup::AllianceChoice> read_order(protocol::ByteReader& in, std::size_t teams) {
    setup::AllianceChoice order;
    order.mode = in.u16();
    order.lead = in.s8();
    const std::uint8_t select = in.u8();
    if (select != NO_WORM_SELECT) {
        order.worm_select = static_cast<sim::WormSelect>(select);
    }

    const std::size_t entries = in.u8();
    if ((order.worm_select && *order.worm_select > sim::WormSelect::RANDOM) || entries > ids::MOST_TEAMS ||
        (entries != 0 && std::cmp_greater_equal(order.lead, entries)) || order.lead < 0) {
        return std::nullopt;
    }

    for (std::size_t index = 0; index < entries; ++index) {
        if (!in.has(2)) {
            return std::nullopt;
        }

        setup::AllianceChoice::Entry& entry = order.entries.emplace_back();
        entry.first_team = in.s8();
        const bool stocked = in.u8() != 0;
        if (entry.first_team < 0 || std::cmp_greater_equal(entry.first_team, teams) ||
            (stocked && !in.has(sizeof(Stock)))) {
            return std::nullopt;
        }

        if (stocked) {
            std::ranges::copy(in.take(sizeof(Stock)), entry.stocked_weapons.emplace().begin());
        }
    }

    return order;
}

// The teams past the sixth into their slots; false when their header doesn't
// read.
bool read_added(protocol::ByteReader& in, std::uint16_t container_format, TeamSlots& teams) {
    if (!in.has(WORD)) {
        return false;
    }

    const std::uint32_t size = in.u32();
    if (size == 0) {
        return in.remaining() == 0;
    }

    if (in.remaining() != size) {
        return false;
    }

    auto header = wagame::parse_header(in.rest(), container_format);
    if (!header) {
        return false;
    }

    std::ranges::move(header->teams | std::views::take(ADDED_TEAMS), teams.begin() + ids::WA_TEAMS);
    return true;
}

std::optional<WideTeams> read_wide(std::span<const std::uint8_t> bytes, const wagame::Header& header) {
    protocol::ByteReader in(bytes);
    if (!in.has(FIXED_SIZE) || in.u8() != VERSION) {
        return std::nullopt;
    }

    std::array<std::int8_t, ids::MOST_TEAMS> colours{};
    std::ranges::generate(colours, [&in] { return in.s8(); });
    const auto teams =
        static_cast<std::size_t>(std::ranges::count_if(colours, [](std::int8_t colour) { return colour != NO_TEAM; }));
    auto order = read_order(in, teams);
    if (!order) {
        return std::nullopt;
    }

    WideTeams wide{.teams = {}, .alliances = std::move(*order)};
    std::ranges::copy(header.teams, wide.teams.begin());
    if (!read_added(in, header.container_format, wide.teams)) {
        return std::nullopt;
    }

    for (std::size_t slot = 0; slot < wide.teams.size(); ++slot) {
        const std::int8_t colour = colours.at(slot);
        auto& team = wide.teams.at(slot);
        if (team.has_value() != (colour != NO_TEAM) || colour < NO_TEAM ||
            std::cmp_greater_equal(colour, ids::TEAM_COLOURS)) {
            return std::nullopt;
        }

        if (team) {
            team->alliance = colour;
        }
    }

    return wide;
}

}  // namespace

bool past_wa_header(const TeamSlots& teams) {
    return std::ranges::any_of(teams | std::views::drop(ids::WA_TEAMS),
                               [](const auto& team) { return team.has_value(); }) ||
           std::ranges::any_of(teams, [](const auto& team) {
               return team && std::cmp_greater_equal(team->alliance, ids::WA_TEAM_COLOURS);
           });
}

void put_wide_teams(wagame::Header& header, const WideTeams& wide) {
    std::ranges::transform(wide.teams | std::views::take(ids::WA_TEAMS), header.teams.begin(), wa_slot);

    Bytes bytes{VERSION};
    for (const auto& team : wide.teams) {
        bytes.push_back(static_cast<std::uint8_t>(team ? team->alliance : NO_TEAM));
    }

    push_order(bytes, wide.alliances);
    const Bytes added = added_header(header, wide.teams);
    push_word(bytes, static_cast<std::uint32_t>(added.size()));
    bytes.insert(bytes.end(), added.begin(), added.end());
    push_word(bytes, static_cast<std::uint32_t>(bytes.size()));
    bytes.insert(bytes.end(), MARK.begin(), MARK.end());
    header.trailing.insert(header.trailing.end(), bytes.begin(), bytes.end());
}

TrailingParts trailing_parts(const wagame::Header& header) {
    const std::span<const std::uint8_t> bytes = header.trailing;
    if (bytes.size() < FOOTER_SIZE || !std::ranges::equal(bytes.last(MARK.size()), MARK)) {
        return {.read = WideTeamsRead::NONE, .wide = {}, .own = bytes};
    }

    const std::size_t size = protocol::ByteReader(bytes.last(FOOTER_SIZE)).u32();
    const std::span<const std::uint8_t> before = bytes.first(bytes.size() - FOOTER_SIZE);
    if (size > before.size()) {
        return {.read = WideTeamsRead::DAMAGED, .wide = {}, .own = before};
    }

    const std::span<const std::uint8_t> own = before.first(before.size() - size);
    auto wide = read_wide(before.last(size), header);
    if (!wide) {
        return {.read = WideTeamsRead::DAMAGED, .wide = {}, .own = own};
    }

    return {.read = WideTeamsRead::HELD, .wide = std::move(*wide), .own = own};
}

TeamSlots teams_of(const wagame::Header& header) {
    TrailingParts parts = trailing_parts(header);
    if (parts.read == WideTeamsRead::HELD) {
        return std::move(parts.wide.teams);
    }

    TeamSlots teams;
    std::ranges::copy(header.teams, teams.begin());
    return teams;
}

}  // namespace wh::match_setup
