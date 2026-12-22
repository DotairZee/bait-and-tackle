// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/match_setup/replay_request.hh>

#include <mission_header.hh>

#include <wh/assets/game_files/builtin_schemes.hh>
#include <wh/assets/game_files/scheme.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <span>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace wh::match_setup {

namespace {

namespace wagame = protocol::wagame;
namespace setup = sim::setup;

// Header format 3 adds the built-in scheme byte.
constexpr std::uint16_t BUILTIN_BYTE_FORMAT = 3;

// A Bait & Tackle match's choice, kept after the header's last field, where
// WA.exe never reads: the mark, then a version byte, the choice's flag byte
// and its Sentry Guns on land as 32 bits. From version 2 a byte follows,
// 1 when the choice names its rows, and then each kind's ammunition and
// delay as 32 bits each, and from version 3 its crates as 32 bits after them.
// A recording of version 1 or 2 has no crates: they read as 0, so no kind
// comes in a crate there, as when it was made. Every number is least
// significant byte first.
constexpr std::array<std::uint8_t, 4> BT_MARK{'B', '&', 'T', 0};
constexpr std::uint8_t BT_FIRST_VERSION = 1;
constexpr std::uint8_t BT_ROWS_VERSION = 2;
constexpr std::uint8_t BT_VERSION = 3;
constexpr std::size_t BT_FIRST_SIZE = BT_MARK.size() + 1 + 1 + 4;
constexpr std::size_t BT_WORD = 4;
constexpr std::size_t BT_OLD_ROW_WORDS = 2;
constexpr std::size_t BT_ROW_WORDS = 3;

void push_word(std::vector<std::uint8_t>& bytes, std::int32_t value) {
    const auto word = static_cast<std::uint32_t>(value);
    for (std::size_t shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<std::uint8_t>(word >> shift));
    }
}

std::int32_t word_at(std::span<const std::uint8_t> bytes, std::size_t at) {
    std::uint32_t word = 0;
    for (std::size_t index = 0; index < BT_WORD; ++index) {
        word |= std::uint32_t{bytes[at + index]} << (8 * index);
    }

    return static_cast<std::int32_t>(word);
}

std::vector<std::uint8_t> bt_bytes(const setup::BtChoice& choice) {
    std::vector<std::uint8_t> bytes(BT_MARK.begin(), BT_MARK.end());
    bytes.push_back(BT_VERSION);
    bytes.push_back(static_cast<std::uint8_t>(choice.on));
    push_word(bytes, choice.sentry_guns_on_land);
    bytes.push_back(static_cast<std::uint8_t>(choice.rows.has_value()));
    if (choice.rows) {
        for (const sim::BtWeaponRow& row : *choice.rows) {
            push_word(bytes, row.ammo);
            push_word(bytes, row.delay);
            push_word(bytes, row.crates);
        }
    }

    return bytes;
}

// The choice the header's trailing bytes keep; a WA.exe recording keeps
// none.
setup::BtChoice bt_choice_of(std::span<const std::uint8_t> trailing) {
    if (trailing.size() < BT_FIRST_SIZE || !std::ranges::equal(trailing.first(BT_MARK.size()), BT_MARK)) {
        return {};
    }

    const std::uint8_t version = trailing[BT_MARK.size()];
    if (version < BT_FIRST_VERSION || version > BT_VERSION) {
        return {};
    }

    setup::BtChoice choice{.on = trailing[BT_MARK.size() + 1] != 0,
                           .sentry_guns_on_land = word_at(trailing, BT_MARK.size() + 2)};
    // The rows, where the choice named them.
    const std::size_t row_words = version == BT_VERSION ? BT_ROW_WORDS : BT_OLD_ROW_WORDS;
    if (version >= BT_ROWS_VERSION &&
        trailing.size() >= BT_FIRST_SIZE + 1 + sim::BT_WEAPON_COUNT * row_words * BT_WORD &&
        trailing[BT_FIRST_SIZE] != 0) {
        std::array<sim::BtWeaponRow, sim::BT_WEAPON_COUNT> rows{};
        std::size_t at = BT_FIRST_SIZE + 1;
        for (sim::BtWeaponRow& row : rows) {
            row.ammo = word_at(trailing, at);
            row.delay = word_at(trailing, at + BT_WORD);
            row.crates = version == BT_VERSION ? word_at(trailing, at + 2 * BT_WORD) : 0;
            at += row_words * BT_WORD;
        }

        choice.rows = rows;
    } else if (version < BT_VERSION) {
        // A recording from before crates names no rows, or names them without
        // crates: the stock it started with, and no kind in a crate.
        auto rows = setup::bt_starting_rows();
        for (sim::BtWeaponRow& row : rows) {
            row.crates = 0;
        }

        choice.rows = rows;
    }

    return choice;
}

setup::TeamChoice::Name name_of(const wagame::Name& name) {
    return std::visit(
        [](const auto& form) -> setup::TeamChoice::Name {
            if constexpr (std::is_same_v<std::decay_t<decltype(form)>, wagame::RawName>) {
                return form;
            } else {
                return form.bytes;
            }
        },
        name);
}

setup::PlayerChoice player_of(const wagame::PlayerSlot& slot) {
    return {
        .name = slot.name.bytes,
        .info = slot.client_info.bytes,
        .league = slot.league.bytes,
        .machine = slot.machine,
        .team_count = slot.team_count,
        .speech_country = slot.speech_country,
        .flames = slot.flames,
    };
}

setup::TeamChoice team_of(const wagame::TeamSlot& slot) {
    setup::TeamChoice team{
        .player = slot.player,
        .alliance = slot.alliance,
        .wins = slot.wins,
        .name = name_of(slot.name),
        .worm_names = {},
        .speech_from_data_root = slot.speech_from_data_root != 0,
        .speech_bank = slot.speech_bank.bytes,
        .fanfare_built_in = slot.fanfare_built_in,
        .fanfare = slot.fanfare.bytes,
        .worm_count = slot.worm_count,
        .handicap = slot.handicap,
        .passive = slot.passive,
        .store_index = slot.store_index,
        .team_weapon = slot.team_weapon,
        .gravestone = slot.gravestone,
        .flag_palette = slot.flag_palette,
        .flag_pixels = slot.flag_pixels,
        .grave_palette = slot.grave_palette,
        .grave_pixels = slot.grave_pixels,
    };
    std::ranges::transform(slot.worm_names, team.worm_names.begin(), name_of);
    return team;
}

setup::AllianceChoice alliances_of(const wagame::AllianceSetup& alliances) {
    setup::AllianceChoice choice{.mode = alliances.earlier_games, .lead = 0, .entries = {}, .worm_select = {}};

    if (!alliances.order) {
        return choice;
    }

    choice.lead = alliances.order->lead;
    choice.worm_select = alliances.order->worm_select.transform(
        [](std::uint8_t select) { return static_cast<sim::WormSelect>(select); });

    for (const wagame::AllianceEntry& entry : alliances.order->alliances) {
        setup::AllianceChoice::Entry& added = choice.entries.emplace_back();
        added.first_team = entry.first_team;

        if (entry.stock && entry.stock->weapons) {
            added.stocked_weapons = entry.stock->weapons;
        }
    }

    return choice;
}

// The replay's prefix as the game writes it: the frame counter, the online
// byte, the format, one time record, the logic version and the kind.
constexpr std::size_t CREATED_PREFIX_SIZE = 15;
constexpr std::uint16_t CREATED_FORMAT = 20;
// Settings byte 8: stockpiling, which gives each alliance its stocked row.
constexpr std::size_t STOCKPILING_OPTION = 8;

wagame::Name header_name(const setup::TeamChoice::Name& name) {
    return std::visit(
        [](const auto& form) -> wagame::Name {
            if constexpr (std::is_same_v<std::decay_t<decltype(form)>, std::vector<std::uint8_t>>) {
                return wagame::CountedString<16>{.bytes = form};
            } else {
                return form;
            }
        },
        name);
}

wagame::PlayerSlot player_slot(const setup::PlayerChoice& player) {
    return {
        .marker = 1,
        .name = {.bytes = player.name},
        .client_info = {.bytes = player.info},
        .league = {.bytes = player.league},
        .machine = player.machine,
        .team_count = player.team_count,
        .speech_country = player.speech_country,
        .flames = player.flames,
    };
}

wagame::TeamSlot team_slot(const setup::TeamChoice& team) {
    wagame::TeamSlot slot{
        .marker = 1,
        .player = team.player,
        .alliance = team.alliance,
        .wins = team.wins,
        .name = header_name(team.name),
        .worm_names = {},
        .speech_from_data_root = static_cast<std::uint8_t>(team.speech_from_data_root ? 1 : 0),
        .speech_bank = {.bytes = team.speech_bank},
        // The game writes it at every header format (20 >= 14).
        .fanfare_built_in = team.fanfare_built_in.value_or(0),
        .fanfare = {.bytes = team.fanfare},
        .worm_count = team.worm_count,
        .handicap = team.handicap,
        .passive = team.passive,
        .store_index = team.store_index,
        .team_weapon = team.team_weapon,
        .gravestone = team.gravestone,
        .flag_palette = team.flag_palette,
        .flag_pixels = team.flag_pixels,
        .grave_palette = team.grave_palette,
        .grave_pixels = team.grave_pixels,
    };
    std::ranges::transform(team.worm_names, slot.worm_names.begin(), header_name);
    return slot;
}

wagame::AllianceSetup alliance_setup(const setup::AllianceChoice& choice, bool stockpiling) {
    wagame::AllianceSetup alliances{.earlier_games = choice.mode, .order = {}};

    if (choice.mode == 0) {
        return alliances;
    }

    wagame::AllianceOrder& order = alliances.order.emplace();
    order.lead = choice.lead;
    order.worm_select = choice.worm_select.transform([](sim::WormSelect select) { return std::to_underlying(select); });

    for (const setup::AllianceChoice::Entry& entry : choice.entries) {
        wagame::AllianceEntry& added = order.alliances.emplace_back();
        added.first_team = entry.first_team;

        if (stockpiling) {
            added.stock = wagame::StockedWeapons{.marker = static_cast<std::uint8_t>(entry.stocked_weapons ? 1 : 0),
                                                 .weapons = entry.stocked_weapons};
        }
    }

    return alliances;
}

void put_teams(wagame::Header& header, const setup::MatchRequest& request) {
    for (std::size_t slot = 0; slot < request.teams.size(); ++slot) {
        if (const auto& team = request.teams[slot]) {
            header.teams[slot] = team_slot(*team);
        }
    }
}

// The prefix's fields a match request keeps.
void put_prefix(setup::MatchRequest& request, const wagame::Header& header) {
    const wagame::HeaderSummary& prefix = header.prefix;
    request.logic_version = prefix.logic_version;
    request.container_format = header.container_format;
    request.header_format = prefix.format_version;
    request.build = header.build_stamp ? static_cast<std::int32_t>(header.build_stamp->build()) : -1;
    request.recorded_online = prefix.recorded_online;
    request.peers = prefix.peers;
    request.plays_recording = true;

    // The game puts each record at the front of the history.
    for (const wagame::TimeRecord& record : std::views::reverse(prefix.times)) {
        request.history.push_back({.time = record.time, .kind = std::to_underlying(record.kind)});
    }
}

// A mission's request: its teams, computer teams too, and its state; no
// players and no alliance order. The scheme's extended options are WA.exe's
// defaults, which its reader sets for a mission; nothing else of the scheme
// is read.
setup::MatchRequest mission_request(const wagame::Header& header, const wagame::MissionSetup& mission,
                                    const setup::HostSwitches& host) {
    setup::MatchRequest request;
    put_prefix(request, header);
    const auto extended = assets::default_extended_options();
    std::ranges::copy(extended, request.scheme.begin() + assets::SCHEME_EXTENDED_OFFSET);

    for (std::size_t slot = 0; slot < header.teams.size(); ++slot) {
        if (const auto& team = header.teams[slot]) {
            request.teams[slot] = team_of(*team);
        }
    }

    request.mission = mission_choice(mission, header.prefix.kind);
    request.host = host;
    return request;
}

}  // namespace

wagame::Header header_from_request(const setup::MatchRequest& request, std::uint32_t creation_time,
                                   const wagame::BuildStamp& build_stamp) {
    wagame::Header header;
    header.container_format = wagame::NEWEST_FORMAT;
    header.prefix = {
        .recorded_online = request.peers != 0,
        .peers = request.peers,
        .format_version = CREATED_FORMAT,
        .times = {{.time = creation_time, .kind = wagame::TimestampKind::CREATION}},
        .logic_version = request.logic_version,
        .kind = wagame::BodyKind::MATCH,
        .size = CREATED_PREFIX_SIZE,
    };

    if (request.mission) {
        header.prefix.kind = mission_kind(*request.mission);
        header.setup = mission_setup(*request.mission);
        header.build_stamp = build_stamp;
        put_teams(header, request);
        return header;
    }

    wagame::MatchSetup match;
    assets::SchemeBody body;
    std::ranges::copy(request.scheme, body.bytes.begin());
    // The bytes the version holds: the options and weapons (V1), the super
    // weapons (V2) and the extended options up to the last that is not
    // WA.exe's default (V3).
    const assets::SchemeClassification cut = assets::classify_scheme(body);
    const std::size_t kept = cut.version == assets::SchemeVersion::V1
                                 ? assets::SCHEME_SUPER_WEAPONS_OFFSET
                                 : assets::SCHEME_EXTENDED_OFFSET + cut.extended_length;
    match.scheme.builtin = request.builtin_scheme;
    match.scheme.version = static_cast<wagame::SchemeVersion>(std::to_underlying(cut.version));
    match.scheme.data.assign(body.bytes.begin(), body.bytes.begin() + static_cast<std::ptrdiff_t>(kept));
    match.seed = request.rolling_seed;
    match.blood_level_default = request.blood_default;
    match.rope_pushes_worm_default = request.rope_knock_default;
    match.local_name.bytes = request.local_name;
    match.local_slot = request.local_slot;

    for (std::size_t slot = 0; slot < request.players.size(); ++slot) {
        if (const auto& player = request.players[slot]) {
            match.players[slot] = player_slot(*player);
        }
    }

    match.alliances = alliance_setup(request.alliances, request.scheme[STOCKPILING_OPTION] != 0);
    header.setup = std::move(match);

    header.build_stamp = build_stamp;
    put_teams(header, request);
    if (request.bt.on) {
        header.trailing = bt_bytes(request.bt);
    }

    return header;
}

std::expected<setup::MatchRequest, setup::SetupStop> request_from_header(const wagame::Header& header,
                                                                         const setup::HostSwitches& host,
                                                                         const assets::BuiltinSchemes& builtins) {
    const auto* match = std::get_if<wagame::MatchSetup>(&header.setup);
    if (match == nullptr) {
        return mission_request(header, std::get<wagame::MissionSetup>(header.setup), host);
    }

    const wagame::HeaderSummary& prefix = header.prefix;
    if (prefix.format_version < BUILTIN_BYTE_FORMAT) {
        return std::unexpected(
            setup::SetupStop{setup::SetupBlocker::BUILTIN_BEFORE_FORMAT_3, "a built-in scheme's number"});
    }

    setup::MatchRequest request;
    put_prefix(request, header);

    const wagame::SchemeBlock& scheme = match->scheme;
    const auto body = assets::scheme_from_replay(builtins, scheme.builtin,
                                                 static_cast<assets::SchemeVersion>(scheme.version), scheme.data);
    std::ranges::copy(body.bytes, request.scheme.begin());
    request.builtin_scheme = scheme.builtin.value_or(-1);

    if (request.builtin_scheme >= 0) {
        const auto file = builtins.file(request.builtin_scheme);
        request.builtin_resource.assign(file.begin(), file.end());
    }

    request.blood_default = match->blood_level_default;
    request.rope_knock_default = match->rope_pushes_worm_default;
    request.local_name = match->local_name.bytes;
    // Below header format 9 the value is -1 with players, 0 without; only
    // its low byte is kept.
    const bool has_players = std::ranges::any_of(match->players, [](const auto& slot) { return slot.has_value(); });
    request.local_slot = match->local_slot.value_or(has_players ? 0xFF : 0);

    for (std::size_t slot = 0; slot < match->players.size(); ++slot) {
        if (const auto& player = match->players[slot]) {
            request.players[slot] = player_of(*player);
        }
    }

    for (std::size_t slot = 0; slot < header.teams.size(); ++slot) {
        const auto& team = header.teams[slot];
        if (!team) {
            continue;
        }

        request.teams[slot] = team_of(*team);
    }

    request.alliances = alliances_of(match->alliances);
    request.rolling_seed = match->seed;
    request.host = host;
    request.bt = bt_choice_of(header.trailing);
    return request;
}

}  // namespace wh::match_setup
