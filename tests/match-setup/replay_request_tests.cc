// SPDX-License-Identifier: GPL-3.0-or-later
// wh::match_setup::request_from_header on the tracked replays and on headers
// built here. What the setup builds from the request was checked against
// WA.exe's own on every replay of both replay folders.
#include <wh/assets/game_files/scheme.hh>
#include <wh/match_setup/replay_request.hh>
#include <wh/protocol/wagame.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/vehicle_kind.hh>

#include <support/builtin_schemes_program.hh>
#include <support/datasets.hh>
#include <support/installed_schemes.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#ifndef WH_PROTOCOL_DATASET_DIR
#error "WH_PROTOCOL_DATASET_DIR must name tests/protocol/dataset"
#endif
namespace wagame = wh::protocol::wagame;
using wh::sim::setup::HostSwitches;
using wh::sim::setup::SetupBlocker;

namespace {

std::vector<std::uint8_t> file_bytes(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(in.tellg()));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return bytes;
}

wagame::Header header_of(const std::string& name) {
    const auto bytes = file_bytes(std::filesystem::path(WH_PROTOCOL_DATASET_DIR) / name);
    const auto file = wagame::parse(bytes);
    REQUIRE(file.has_value());
    auto header = wagame::parse_header(file.value().header, file.value().container_format);
    REQUIRE(header.has_value());
    return std::move(header).value();
}

// A kind 1 header with one player and two teams in two alliances.
wagame::Header small_header() {
    wagame::Header header;
    header.prefix.format_version = 20;
    header.prefix.logic_version = 500;
    header.prefix.kind = wagame::BodyKind::MATCH;
    header.prefix.times = {{.time = 10, .kind = wagame::TimestampKind::REDUB},
                           {.time = 20, .kind = wagame::TimestampKind::CREATION}};
    wagame::MatchSetup match;
    match.scheme.builtin = std::int8_t{-1};
    match.scheme.version = wagame::SchemeVersion::V1;
    match.scheme.data.assign(0xD8, 3);
    match.seed = 1234;
    match.local_slot = std::uint8_t{0};
    match.players[0] = wagame::PlayerSlot{};
    match.players[0].value().name.bytes = {'P', 'i', 'o'};
    match.alliances.earlier_games = 2;
    match.alliances.order = wagame::AllianceOrder{
        .lead = 1,
        .alliances = {{.first_team = 0, .stock = {}},
                      {.first_team = 0,
                       .stock = wagame::StockedWeapons{.marker = 1, .weapons = std::array<std::uint8_t, 0x8E>{}}}},
        .worm_select = std::to_underlying(wh::sim::WormSelect::CHOSEN)};
    header.setup = match;

    for (std::size_t slot = 0; slot < 2; ++slot) {
        wagame::TeamSlot team;
        team.alliance = static_cast<std::int8_t>(slot);
        team.name = wagame::CountedString<16>{.bytes = {'T'}};
        team.worm_names.fill(wagame::RawName{'W'});
        header.teams[slot * 2] = team;
    }

    header.build_stamp = wagame::BuildStamp{.key = 0xEF5B5835, .exe_stamp = 0};
    return header;
}

}  // namespace

TEST_CASE("a replay's header becomes the match request field by field", "[replay request]") {
    for (const char* name : {"offline-500-long.WAgame", "offline-500-short.WAgame", "offline-logic0.WAgame",
                             "offline-2017-header-only.WAgame"}) {
        INFO(name);
        const wagame::Header header = header_of(name);
        const auto request =
            wh::match_setup::request_from_header(header, HostSwitches{}, wh::assets::test::made_builtin_schemes());
        REQUIRE(request.has_value());
        const auto& match = std::get<wagame::MatchSetup>(header.setup);
        CHECK(request->logic_version == header.prefix.logic_version);
        CHECK(request->header_format == header.prefix.format_version);
        CHECK(request->rolling_seed == match.seed);
        CHECK(request->history.size() == header.prefix.times.size());
        const auto body = wh::assets::scheme_from_replay(wh::assets::test::made_builtin_schemes(), match.scheme.builtin,
                                                         static_cast<wh::assets::SchemeVersion>(match.scheme.version),
                                                         match.scheme.data);
        CHECK(std::ranges::equal(request->scheme, body.bytes));

        for (std::size_t slot = 0; slot < header.teams.size(); ++slot) {
            CHECK(request->teams[slot].has_value() == header.teams[slot].has_value());
        }

        for (std::size_t slot = 0; slot < match.players.size(); ++slot) {
            CHECK(request->players[slot].has_value() == match.players[slot].has_value());
        }
    }
}

TEST_CASE("a built header's fields land where the setup reads them", "[replay request]") {
    const wagame::Header header = small_header();
    HostSwitches host;
    host.from_wormnet = true;
    const auto request = wh::match_setup::request_from_header(header, host, wh::assets::test::made_builtin_schemes());
    REQUIRE(request.has_value());
    CHECK(request->build == 0x47C);
    CHECK(request->host == host);
    // The records are pushed at the front, so the creation record is first.
    REQUIRE(request->history.size() == 2);
    CHECK(request->history[0].time == 20);
    CHECK(request->history[1].kind == std::to_underlying(wagame::TimestampKind::REDUB));
    CHECK(request->builtin_scheme == -1);
    CHECK(request->builtin_resource.empty());
    CHECK(request->local_slot == 0);
    CHECK(request->players[0].value().name == std::vector<std::uint8_t>{'P', 'i', 'o'});
    CHECK(request->teams[2].value().alliance == 1);
    CHECK(std::get<std::vector<std::uint8_t>>(request->teams[2].value().name) == std::vector<std::uint8_t>{'T'});
    CHECK(std::get<std::array<std::uint8_t, 17>>(request->teams[0].value().worm_names[7])[0] == 'W');
    CHECK(request->alliances.mode == 2);
    CHECK(request->alliances.lead == 1);
    REQUIRE(request->alliances.entries.size() == 2);
    CHECK_FALSE(request->alliances.entries[0].stocked_weapons.has_value());
    CHECK(request->alliances.entries[1].stocked_weapons.has_value());
    CHECK(request->alliances.worm_select == wh::sim::WormSelect::CHOSEN);
}

TEST_CASE("a built-in scheme brings its resource, and no stamp is build -1", "[replay request]") {
    wagame::Header header = small_header();
    header.build_stamp.reset();
    auto& match = std::get<wagame::MatchSetup>(header.setup);
    match.scheme.builtin = std::int8_t{5};
    match.local_slot.reset();
    match.alliances = {};
    const auto request =
        wh::match_setup::request_from_header(header, HostSwitches{}, wh::assets::test::made_builtin_schemes());
    REQUIRE(request.has_value());
    CHECK(request->build == -1);
    CHECK(request->builtin_scheme == 5);
    CHECK(std::ranges::equal(request->builtin_resource, wh::assets::test::made_builtin_schemes().file(5)));
    // Below header format 9 the slot is -1 with players.
    CHECK(request->local_slot == 0xFF);
    CHECK(request->alliances.entries.empty());

    match.players[0].reset();
    CHECK(wh::match_setup::request_from_header(header, HostSwitches{}, wh::assets::test::made_builtin_schemes())
              ->local_slot == 0);
}

TEST_CASE("a header below format 3 stops the request", "[replay request]") {
    wagame::Header old = small_header();
    old.prefix.format_version = 2;
    CHECK(wh::match_setup::request_from_header(old, HostSwitches{}, wh::assets::test::made_builtin_schemes())
              .error()
              .blocker == SetupBlocker::BUILTIN_BEFORE_FORMAT_3);
}

TEST_CASE("a computer team is set up as one", "[replay request]") {
    wagame::Header header = small_header();
    wagame::TeamSlot computer{};
    computer.player = -1;
    header.teams[0] = computer;
    const auto request =
        wh::match_setup::request_from_header(header, HostSwitches{}, wh::assets::test::made_builtin_schemes());
    REQUIRE(request.has_value());
    const auto& team = request.value().teams[0];
    REQUIRE(team.has_value());
    CHECK(team.value().player == -1);
}

namespace {

struct Rewritten {
    std::size_t files = 0;  // headers WA.exe wrote as it writes them now
    std::size_t alike = 0;  // of those, written again byte for byte
    std::vector<std::string> different;
};

// Every header WA.exe 3.8.1 wrote in `folder` (container and header format 20,
// one time record, kind 1, build 0x47C) and no file's mission or computer team
// stops: the request it gives, written again.
Rewritten rewrite_headers(const std::filesystem::path& folder) {
    Rewritten rewritten;

    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() != ".WAgame") {
            continue;
        }

        const auto bytes = file_bytes(entry.path());
        const auto file = wagame::parse(bytes);
        if (!file || file->container_format != wagame::NEWEST_FORMAT) {
            continue;
        }

        const auto header = wagame::parse_header(file->header, file->container_format);
        if (!header || header->prefix.format_version != wagame::NEWEST_FORMAT || header->prefix.times.size() != 1 ||
            !header->build_stamp || header->build_stamp->key != wh::match_setup::BUILD_STAMP_3_8_1.key) {
            continue;
        }

        const auto request = wh::match_setup::request_from_header(header.value(), HostSwitches{},
                                                                  wh::testing::installed_builtin_schemes());
        if (!request) {
            continue;
        }

        ++rewritten.files;
        const auto written = wagame::write_header(wh::match_setup::header_from_request(
            request.value(), header->prefix.times.front().time, header->build_stamp.value()));
        if (written && written.value() == file->header) {
            ++rewritten.alike;
        } else {
            rewritten.different.push_back(entry.path().filename().string());
        }
    }

    return rewritten;
}

}  // namespace

TEST_CASE("a request's header is the one WA.exe wrote for it", "[replay request]") {
    const Rewritten tracked = rewrite_headers(WH_PROTOCOL_DATASET_DIR);
    INFO(std::format("{}", tracked.different));
    CHECK(tracked.files == 4);
    CHECK(tracked.alike == tracked.files);
    const Rewritten dataset = rewrite_headers(wh::testing::replays());
    INFO(std::format("{} of {}: {}", dataset.alike, dataset.files, dataset.different));
    CHECK(dataset.files == 52);
    CHECK(dataset.alike == dataset.files);
}

TEST_CASE("the header of a live request is format 20 with its creation time and 3.8.1's stamp", "[replay request]") {
    wh::sim::setup::MatchRequest request;
    request.logic_version = 500;
    request.scheme = wh::assets::test::made_builtin_schemes().load(2).bytes;
    request.builtin_scheme = 2;
    wh::sim::setup::TeamChoice team;
    team.name = std::vector<std::uint8_t>{'A'};
    team.worm_names.fill(std::vector<std::uint8_t>{'W'});
    request.teams[0] = team;
    const wagame::Header header = wh::match_setup::header_from_request(request, 1234);
    CHECK(header.container_format == 20);
    CHECK(header.prefix.format_version == 20);
    CHECK(header.prefix.times == std::vector<wagame::TimeRecord>{{.time = 1234}});
    CHECK_FALSE(header.prefix.recorded_online);
    CHECK(header.build_stamp == wh::match_setup::BUILD_STAMP_3_8_1);
    const auto& match = std::get<wagame::MatchSetup>(header.setup);
    CHECK(match.scheme.version == wagame::SchemeVersion::V1);
    CHECK(match.scheme.data.size() == 0xD8);
    CHECK_FALSE(match.alliances.order.has_value());
    const auto written = wagame::write_header(header);
    REQUIRE(written.has_value());
    const auto again = wagame::parse_header(written.value(), 20);
    REQUIRE(again.has_value());
    CHECK(again.value() == header);
}

TEST_CASE("a live request's header keeps its scheme's super weapons, and its teams' banks from the data folder",
          "[replay request]") {
    wh::sim::setup::MatchRequest request;
    request.logic_version = 500;
    request.scheme = wh::assets::test::made_builtin_schemes().load(2).bytes;
    request.builtin_scheme = 2;
    // A super weapon with ammunition makes the scheme V2.
    request.scheme.at(wh::assets::SCHEME_SUPER_WEAPONS_OFFSET) = 1;
    wh::sim::setup::TeamChoice team;
    team.name = std::vector<std::uint8_t>{'A'};
    team.worm_names.fill(std::vector<std::uint8_t>{'W'});
    team.speech_from_data_root = true;
    request.teams[0] = team;
    const wagame::Header header = wh::match_setup::header_from_request(request, 1234);
    const auto& match = std::get<wagame::MatchSetup>(header.setup);
    CHECK(match.scheme.version == wagame::SchemeVersion::V2);
    CHECK(match.scheme.data.size() == wh::assets::SCHEME_EXTENDED_OFFSET);
    REQUIRE(header.teams[0].has_value());
    CHECK(header.teams[0].value().speech_from_data_root == 1);
}

TEST_CASE("a stockpiling request's alliances carry their stocked rows into its header", "[replay request]") {
    wagame::Header header = small_header();
    // An alliance whose row is marked but holds no weapons has none.
    std::get<wagame::MatchSetup>(header.setup).alliances.order.value().alliances[0].stock =
        wagame::StockedWeapons{.marker = 0, .weapons = {}};
    const auto request =
        wh::match_setup::request_from_header(header, HostSwitches{}, wh::assets::test::made_builtin_schemes());
    REQUIRE(request.has_value());
    const auto& entries = request.value().alliances.entries;
    REQUIRE(entries.size() == 2);
    CHECK_FALSE(entries[0].stocked_weapons.has_value());
    REQUIRE(entries[1].stocked_weapons.has_value());
    // Scheme byte 8 is set: the match is stockpiling.
    REQUIRE(request.value().scheme[8] != 0);
    const wagame::Header built = wh::match_setup::header_from_request(request.value(), 20);
    const auto& order = std::get<wagame::MatchSetup>(built.setup).alliances.order;
    REQUIRE(order.has_value());
    REQUIRE(order.value().alliances.size() == 2);
    CHECK(order.value().alliances[0].stock == wagame::StockedWeapons{.marker = 0, .weapons = {}});
    CHECK(order.value().alliances[1].stock ==
          wagame::StockedWeapons{.marker = 1, .weapons = entries[1].stocked_weapons});
    // Without stockpiling the rows stay out.
    wh::sim::setup::MatchRequest plain = request.value();
    plain.scheme[8] = 0;
    const wagame::Header unstocked = wh::match_setup::header_from_request(plain, 20);
    CHECK_FALSE(std::get<wagame::MatchSetup>(unstocked.setup).alliances.order.value().alliances[1].stock.has_value());
}

TEST_CASE("a Bait & Tackle match's header keeps its choice where WA.exe never reads, and a WA match's none",
          "[replay request][bt weapons]") {
    wh::sim::setup::MatchRequest request;
    request.logic_version = 500;
    request.scheme = wh::assets::test::made_builtin_schemes().load(2).bytes;
    request.builtin_scheme = 2;
    wh::sim::setup::TeamChoice team;
    team.name = std::vector<std::uint8_t>{'A'};
    team.worm_names.fill(std::vector<std::uint8_t>{'W'});
    request.teams[0] = team;
    CHECK(wh::match_setup::header_from_request(request, 1234).trailing.empty());

    request.bt = {.on = true, .sentry_guns_on_land = 0x01020304};
    const wagame::Header header = wh::match_setup::header_from_request(request, 1234);
    constexpr std::size_t KINDS = wh::sim::BT_WEAPON_COUNT;
    constexpr std::size_t VERSIONS = wh::sim::WORMS2_VERSIONS;
    constexpr std::size_t WMD_VERSIONS = wh::sim::VERSIONED_WEAPONS.size() - VERSIONS;
    constexpr std::size_t COUNTS = wh::sim::COUNTED_WEAPONS.size();
    // Whether crafting is on and its two supplies.
    constexpr std::size_t CRAFTING = 3;
    constexpr std::size_t RULE = 6;
    // How many vehicles and guns, their drops, and the kinds left out.
    // And after them crafting's pace.
    constexpr std::size_t VEHICLES = 5;
    constexpr std::size_t PACE = 1;
    REQUIRE(header.trailing.size() ==
            11 + (KINDS * 12) + VERSIONS + RULE + COUNTS + WMD_VERSIONS + CRAFTING + VEHICLES + PACE);
    CHECK(std::vector(header.trailing.begin(), header.trailing.begin() + 11) ==
          std::vector<std::uint8_t>{'B', '&', 'T', 0, 10, 1, 4, 3, 2, 1, KINDS});
    const auto written = wagame::write_header(header);
    REQUIRE(written.has_value());
    const auto again = wagame::parse_header(written.value(), 20);
    REQUIRE(again.has_value());
    const auto read =
        wh::match_setup::request_from_header(again.value(), HostSwitches{}, wh::assets::test::made_builtin_schemes());
    REQUIRE(read.has_value());
    // Naming no rows it is played with the starting ones, which the
    // recording keeps.
    request.bt.rows = wh::sim::setup::bt_starting_rows();
    CHECK(read->bt == request.bt);

    // Each of WA's weapons that plays as Worms 2's is a 1 after them, before the
    // sudden death rule.
    request.bt.versions = {wh::sim::WeaponVersion::WORMS2, wh::sim::WeaponVersion::ARMAGEDDON,
                           wh::sim::WeaponVersion::WORMS2};
    // The shots it counts follow the rule, and then a 1 for each that plays as
    // W.M.D's.
    request.bt.counts = {3, 2, 3, 6, 20};
    request.bt.versions.at(VERSIONS + 1) = wh::sim::WeaponVersion::WMD;
    request.bt.versions.back() = wh::sim::WeaponVersion::WMD;
    const wagame::Header versioned = wh::match_setup::header_from_request(request, 1234);
    CHECK(std::vector(
              versioned.trailing.end() -
                  static_cast<std::ptrdiff_t>(VERSIONS + RULE + COUNTS + WMD_VERSIONS + CRAFTING + VEHICLES + PACE),
              versioned.trailing.end()) == std::vector<std::uint8_t>{1,  0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 2, 3, 6,
                                                                     20, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    CHECK(
        wh::match_setup::request_from_header(versioned, HostSwitches{}, wh::assets::test::made_builtin_schemes())->bt ==
        request.bt);

    // With its rows, each kind's ammunition, delay and crates follow.
    std::array<wh::sim::BtWeaponRow, KINDS> rows{};
    for (std::size_t kind = 0; kind < rows.size(); ++kind) {
        rows.at(kind) = {.ammo = static_cast<std::int32_t>(kind) - 1,
                         .delay = static_cast<std::int32_t>(kind) * 2,
                         .crates = static_cast<std::int32_t>(kind) % 6};
    }

    request.bt.rows = rows;
    const wagame::Header with_rows = wh::match_setup::header_from_request(request, 1234);
    REQUIRE(with_rows.trailing.size() ==
            11 + (KINDS * 12) + VERSIONS + RULE + COUNTS + WMD_VERSIONS + CRAFTING + VEHICLES + PACE);
    CHECK(with_rows.trailing[10] == KINDS);
    CHECK(std::vector(with_rows.trailing.begin() + 11, with_rows.trailing.begin() + 23) ==
          std::vector<std::uint8_t>{0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0});
    CHECK(std::vector(with_rows.trailing.begin() + 23, with_rows.trailing.begin() + 35) ==
          std::vector<std::uint8_t>{0, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0});
    const auto read_rows =
        wh::match_setup::request_from_header(with_rows, HostSwitches{}, wh::assets::test::made_builtin_schemes());
    REQUIRE(read_rows.has_value());
    CHECK(read_rows->bt == request.bt);

    const auto read_bt = [](const std::vector<std::uint8_t>& trailing) {
        wagame::Header older = small_header();
        older.trailing = trailing;
        const auto older_request =
            wh::match_setup::request_from_header(older, HostSwitches{}, wh::assets::test::made_builtin_schemes());
        REQUIRE(older_request.has_value());
        return older_request->bt;
    };

    // The six before the shots are the sudden death rule: how it starts, whether
    // the water rises by the round and B&T's weapons are out, and its turns.
    request.bt.weapons = false;
    request.bt.sudden_death = {.start = wh::sim::SuddenDeathStart::TEAM_TURNS, .turns = 0x0102, .water_by_round = true};
    const wagame::Header ruled = wh::match_setup::header_from_request(request, 1234);
    const auto rule_at = static_cast<std::ptrdiff_t>(RULE + COUNTS + WMD_VERSIONS + CRAFTING + VEHICLES + PACE);
    CHECK(std::vector(ruled.trailing.end() - rule_at, ruled.trailing.end() - rule_at + RULE) ==
          std::vector<std::uint8_t>{3, 3, 0x02, 0x01, 0, 0});
    CHECK(read_bt(ruled.trailing) == request.bt);

    // A start this build doesn't know is WA's rule.
    std::vector<std::uint8_t> unknown = ruled.trailing;
    *(unknown.end() - rule_at) = 6;
    CHECK(read_bt(unknown).sudden_death == wh::sim::SuddenDeathRule{});

    // Made by a build that knew fewer kinds, it has none of the later ones.
    constexpr std::size_t FIRST_KINDS = 8;
    const auto rows_of = [&](std::size_t kinds) {
        auto kept = rows;
        std::ranges::fill(std::span(kept).subspan(kinds), wh::sim::BtWeaponRow{});
        return kept;
    };
    const auto bytes_of = [&](std::uint8_t version, std::uint8_t rows_byte, std::size_t kinds) {
        std::vector<std::uint8_t> bytes(with_rows.trailing.begin(),
                                        with_rows.trailing.begin() + 11 + static_cast<std::ptrdiff_t>(kinds * 12));
        bytes[4] = version;
        bytes[10] = rows_byte;
        return bytes;
    };
    constexpr std::size_t LAST_WORMS2 = VERSIONS - 1;
    std::vector<std::uint8_t> nine = bytes_of(8, 9, 9);
    CHECK(read_bt(nine).rows == rows_of(9));
    CHECK(read_bt(nine).versions == wh::sim::BtVersions{});
    nine.insert(nine.end(), {0, 0, 0, 0, 0, 0, 1});
    CHECK(read_bt(nine).versions.at(LAST_WORMS2) == wh::sim::WeaponVersion::WORMS2);
    CHECK(read_bt(nine).sudden_death == wh::sim::SuddenDeathRule{});
    CHECK(read_bt(nine).weapons);
    nine.insert(nine.end(), {3, 0, 9, 0, 0, 0});
    CHECK(read_bt(nine).sudden_death ==
          wh::sim::SuddenDeathRule{.start = wh::sim::SuddenDeathStart::TEAM_TURNS, .turns = 9});
    // Its shots cut short are WA's.
    nine.insert(nine.end(), {3, 2, 3, 6});
    CHECK(read_bt(nine).counts == wh::sim::BtCounts{});
    nine.push_back(20);
    CHECK(read_bt(nine).counts == wh::sim::BtCounts{3, 2, 3, 6, 20});
    // W.M.D's versions cut short are WA's.
    nine.insert(nine.end(), {1, 0, 0, 0, 0});
    CHECK(read_bt(nine).versions.at(VERSIONS) == wh::sim::WeaponVersion::ARMAGEDDON);
    nine.push_back(1);
    CHECK(read_bt(nine).versions.at(VERSIONS) == wh::sim::WeaponVersion::WMD);
    CHECK(read_bt(nine).versions.back() == wh::sim::WeaponVersion::WMD);
    // Version 6 had none of them.
    std::vector<std::uint8_t> sixth = nine;
    sixth[4] = 6;
    CHECK(read_bt(sixth).counts == wh::sim::BtCounts{3, 2, 3, 6, 20});
    CHECK(read_bt(sixth).versions.at(LAST_WORMS2) == wh::sim::WeaponVersion::WORMS2);
    CHECK(read_bt(sixth).versions.back() == wh::sim::WeaponVersion::ARMAGEDDON);

    // More kinds than this build knows, no rows, or rows cut short, and it is
    // no match this build can play.
    CHECK_FALSE(read_bt(bytes_of(8, KINDS + 1, KINDS)).on);
    CHECK_FALSE(read_bt(bytes_of(8, 0, 0)).on);
    CHECK_FALSE(read_bt(bytes_of(8, KINDS, KINDS - 1)).on);

    // Version 5 had the first eight kinds and the sudden death rule, and no
    // shots.
    std::vector<std::uint8_t> fifth = bytes_of(5, 1, FIRST_KINDS);
    fifth.insert(fifth.end(), {0, 0, 0, 0, 0, 0, 1, 5, 2, 4, 0, 0, 0, 3, 2, 3, 6, 20});
    CHECK(read_bt(fifth).rows == rows_of(FIRST_KINDS));
    CHECK(read_bt(fifth).versions.at(LAST_WORMS2) == wh::sim::WeaponVersion::WORMS2);
    CHECK(read_bt(fifth).sudden_death ==
          wh::sim::SuddenDeathRule{.start = wh::sim::SuddenDeathStart::STALEMATE, .turns = 4});
    CHECK_FALSE(read_bt(fifth).weapons);
    CHECK(read_bt(fifth).counts == wh::sim::BtCounts{});

    // Version 4 had the same without the rule, its rows byte 1 when it named rows;
    // naming none it was played with their starting rows.
    auto first_rows = wh::sim::setup::bt_starting_rows();
    std::ranges::fill(std::span(first_rows).subspan(FIRST_KINDS), wh::sim::BtWeaponRow{});
    std::vector<std::uint8_t> fourth = bytes_of(4, 1, FIRST_KINDS);
    fourth.insert(fourth.end(), {0, 0, 0, 0, 0, 0, 1});
    CHECK(read_bt(fourth).rows == rows_of(FIRST_KINDS));
    CHECK(read_bt(fourth).versions.at(LAST_WORMS2) == wh::sim::WeaponVersion::WORMS2);
    const wh::sim::setup::BtChoice unnamed = read_bt({'B', '&', 'T', 0, 4, 1, 4, 3, 2, 1, 0, 1, 0, 0, 0, 0, 0, 0});
    CHECK(unnamed.on);
    CHECK(unnamed.sentry_guns_on_land == 0x01020304);
    CHECK(unnamed.rows == first_rows);
    CHECK(unnamed.versions.front() == wh::sim::WeaponVersion::WORMS2);

    // Version 3 kept the same without the versions, so every weapon is WA's.
    const std::vector<std::uint8_t> third = bytes_of(3, 1, FIRST_KINDS);
    CHECK(read_bt(third).rows == rows_of(FIRST_KINDS));
    CHECK(read_bt(third).versions == wh::sim::BtVersions{});

    // Its rows cut short, or after a rows byte of 0, are the starting ones.
    for (const std::vector<std::uint8_t>& trailing :
         {std::vector<std::uint8_t>(third.begin(), third.end() - 1), bytes_of(3, 0, FIRST_KINDS)}) {
        const wh::sim::setup::BtChoice choice = read_bt(trailing);
        CHECK(choice.on);
        CHECK(choice.sentry_guns_on_land == 0x01020304);
        CHECK(choice.rows == first_rows);
    }

    // Versions 1 and 2 kept no crates: a recording of either plays as it did,
    // each kind with the stock it started with and no crates.
    auto no_crates = first_rows;
    for (wh::sim::BtWeaponRow& row : no_crates) {
        row.crates = 0;
    }

    // One that ends where its rows would begin named none.
    CHECK(read_bt({'B', '&', 'T', 0, 3, 1, 4, 3, 2, 1}).rows == first_rows);

    // Version 1 kept no rows.
    const wh::sim::setup::BtChoice first = read_bt({'B', '&', 'T', 0, 1, 1, 4, 3, 2, 1});
    CHECK(first.on);
    CHECK(first.sentry_guns_on_land == 0x01020304);
    CHECK(first.rows == no_crates);

    // Version 2 named its rows, ammunition and delay only; cut short, or after
    // a rows byte of 0, it named none.
    std::vector<std::uint8_t> second{'B', '&', 'T', 0, 2, 1, 4, 3, 2, 1, 1};
    std::array<wh::sim::BtWeaponRow, KINDS> second_rows{};
    for (std::size_t kind = 0; kind < FIRST_KINDS; ++kind) {
        second.insert(second.end(),
                      {static_cast<std::uint8_t>(kind + 5), 0, 0, 0, static_cast<std::uint8_t>(kind), 0, 0, 0});
        second_rows.at(kind) = {
            .ammo = static_cast<std::int32_t>(kind) + 5, .delay = static_cast<std::int32_t>(kind), .crates = 0};
    }

    const wh::sim::setup::BtChoice second_choice = read_bt(second);
    CHECK(second_choice.on);
    CHECK(second_choice.rows == second_rows);

    std::vector<std::uint8_t> second_off = second;
    second_off[10] = 0;
    CHECK(read_bt(second_off).rows == no_crates);
    CHECK(read_bt(std::vector<std::uint8_t>(second.begin(), second.end() - 1)).rows == no_crates);

    // Crafting is three bytes near the end: whether it is on, what each alliance
    // starts with, and its crates. The rest is the same match's without it.
    for (const bool rows_named : {false, true}) {
        wh::sim::setup::MatchRequest crafted = request;
        crafted.bt.weapons = rows_named;
        crafted.bt.crafting = {
            .on = true, .starting_parts = wh::sim::PartSupply::LOTS, .part_crates = wh::sim::PartSupply::NONE};
        if (!rows_named) {
            crafted.bt.rows.reset();
        }

        const wagame::Header kept_header = wh::match_setup::header_from_request(crafted, 1234);
        const std::vector<std::uint8_t>& crafted_bytes = kept_header.trailing;
        wh::sim::setup::MatchRequest without = crafted;
        without.bt.crafting = {};
        std::vector<std::uint8_t> expected = wh::match_setup::header_from_request(without, 1234).trailing;
        // The vehicles' bytes follow crafting's, and then its pace.
        constexpr std::ptrdiff_t AFTER = VEHICLES + PACE;
        constexpr std::ptrdiff_t FROM_END = CRAFTING + AFTER;
        CHECK(std::vector(expected.end() - FROM_END, expected.end()) == std::vector<std::uint8_t>(CRAFTING + AFTER));
        std::ranges::copy(std::array<std::uint8_t, CRAFTING>{1, 3, 0}, expected.end() - FROM_END);
        CHECK(crafted_bytes == expected);
        // Rows it doesn't name are written as the starting ones.
        wh::sim::setup::BtChoice played = crafted.bt;
        played.rows = played.rows.value_or(wh::sim::setup::bt_starting_rows());
        CHECK(read_bt(crafted_bytes) == played);
        CHECK(wh::match_setup::command_stream(20, kept_header).own_commands);

        // Cut short it is off; a supply no version writes is the setup's own.
        const wh::sim::setup::BtChoice cut =
            read_bt(std::vector(crafted_bytes.begin(), crafted_bytes.end() - AFTER - 1));
        CHECK_FALSE(cut.crafting.on);
        CHECK(cut.weapons == crafted.bt.weapons);
        CHECK(cut.versions == crafted.bt.versions);
        CHECK_FALSE(read_bt(std::vector(crafted_bytes.begin(), crafted_bytes.end() - FROM_END)).crafting.on);
        std::vector<std::uint8_t> supplied = crafted_bytes;
        *(supplied.end() - AFTER - 1) = 4;
        const wh::sim::CraftingSetup some{
            .on = true, .starting_parts = wh::sim::PartSupply::LOTS, .part_crates = wh::sim::PartSupply::SOME};
        CHECK(read_bt(supplied).crafting == some);

        // The last byte is a 1 where what is made comes at once; one no version
        // writes, bytes cut short and version 9's, which had none, all wait.
        wh::sim::setup::MatchRequest at_once = crafted;
        at_once.bt.crafting.pace = wh::sim::CraftingPace::SAME_TURN;
        const std::vector<std::uint8_t> fast = wh::match_setup::header_from_request(at_once, 1234).trailing;
        std::vector<std::uint8_t> last = crafted_bytes;
        last.back() = 1;
        CHECK(fast == last);
        CHECK(read_bt(fast).crafting == at_once.bt.crafting);
        last.back() = 2;
        CHECK(read_bt(last).crafting == crafted.bt.crafting);
        CHECK(read_bt(std::vector(fast.begin(), fast.end() - 1)).crafting == crafted.bt.crafting);
        std::vector<std::uint8_t> ninth = fast;
        ninth[4] = 9;
        CHECK(read_bt(ninth).crafting == crafted.bt.crafting);
        ninth.pop_back();
        CHECK(read_bt(ninth) == played);

        // Version 7 had its two supplies right after the shots.
        std::vector<std::uint8_t> seventh(crafted_bytes.begin(),
                                          crafted_bytes.end() - static_cast<std::ptrdiff_t>(WMD_VERSIONS) - FROM_END);
        seventh[4] = 7;
        seventh.insert(seventh.end(), {3, 4});
        CHECK(read_bt(seventh).crafting == some);
        CHECK(read_bt(seventh).counts == crafted.bt.counts);
        CHECK(read_bt(seventh).versions.back() == wh::sim::WeaponVersion::ARMAGEDDON);
        seventh.pop_back();
        CHECK_FALSE(read_bt(seventh).crafting.on);
    }

    CHECK_FALSE(wh::match_setup::command_stream(20, with_rows).own_commands);

    // Bytes that are not the mark, a later version, or too few read as a WA
    // match.
    for (const std::vector<std::uint8_t>& trailing : {std::vector<std::uint8_t>{'B', '&', 'T', 0, 1, 1, 4, 3, 2},
                                                      std::vector<std::uint8_t>{'B', '&', 'X', 0, 1, 1, 4, 3, 2, 1},
                                                      std::vector<std::uint8_t>{'B', '&', 'T', 0, 11, 1, 4, 3, 2, 1},
                                                      std::vector<std::uint8_t>{'B', '&', 'T', 0, 0, 1, 4, 3, 2, 1}}) {
        CHECK_FALSE(read_bt(trailing).on);
    }

    // A flag byte of 0 keeps the match a WA match.
    wagame::Header off = small_header();
    off.trailing = {'B', '&', 'T', 0, 1, 0, 0, 0, 0, 0};
    CHECK_FALSE(
        wh::match_setup::request_from_header(off, HostSwitches{}, wh::assets::test::made_builtin_schemes())->bt.on);
}

TEST_CASE("a match's vehicles are five bytes near the end of its header's choice, none past what a match may have",
          "[replay request][vehicles]") {
    constexpr std::size_t VEHICLES = 5;
    // Crafting's pace comes after them.
    constexpr std::ptrdiff_t FROM_END = VEHICLES + 1;
    constexpr std::uint32_t EVERY_KIND = (1U << wh::sim::VEHICLE_KINDS) - 1;
    wh::sim::setup::MatchRequest request;
    request.logic_version = 500;
    request.scheme = wh::assets::test::made_builtin_schemes().load(2).bytes;
    request.builtin_scheme = 2;
    wh::sim::setup::TeamChoice team;
    team.name = std::vector<std::uint8_t>{'A'};
    team.worm_names.fill(std::vector<std::uint8_t>{'W'});
    request.teams[0] = team;
    request.bt = {.on = true, .weapons = false};
    const auto read = [](const wagame::Header& header) {
        const auto again =
            wh::match_setup::request_from_header(header, HostSwitches{}, wh::assets::test::made_builtin_schemes());
        REQUIRE(again.has_value());
        return again->bt;
    };
    const wagame::Header without = wh::match_setup::header_from_request(request, 1234);
    CHECK_FALSE(read(without).vehicles.any());
    CHECK_FALSE(wh::match_setup::command_stream(20, without).own_commands);

    // How many vehicles, how many guns, the chance of a drop, then a bit for
    // each kind left out: here the Helicopter's and the last two guns'.
    request.bt.vehicles = {.vehicles = 4, .guns = 3, .drop_percent = 25, .left_out = 0x302};
    const wagame::Header header = wh::match_setup::header_from_request(request, 1234);
    REQUIRE(header.trailing.size() == without.trailing.size());
    std::vector<std::uint8_t> expected = without.trailing;
    std::ranges::copy(std::array<std::uint8_t, VEHICLES>{4, 3, 25, 0x02, 0x03}, expected.end() - FROM_END);
    CHECK(header.trailing == expected);

    // The recording gives them back, and the rest as it was.
    const auto written = wagame::write_header(header);
    REQUIRE(written.has_value());
    const auto parsed = wagame::parse_header(written.value(), 20);
    REQUIRE(parsed.has_value());
    request.bt.rows = wh::sim::setup::bt_starting_rows();
    CHECK(read(parsed.value()) == request.bt);
    CHECK(wh::match_setup::command_stream(20, parsed.value()).own_commands);

    // Any one of the three gives the recording their commands.
    for (const wh::sim::VehicleSetup vehicles : {wh::sim::VehicleSetup{.vehicles = 1}, wh::sim::VehicleSetup{.guns = 1},
                                                 wh::sim::VehicleSetup{.drop_percent = 5}}) {
        request.bt.vehicles = vehicles;
        const wagame::Header some = wh::match_setup::header_from_request(request, 1234);
        CHECK(read(some).vehicles == vehicles);
        CHECK(wh::match_setup::command_stream(20, some).own_commands);
    }

    // More than a match may have is the most it may; a bit past the last kind
    // is no kind's.
    wagame::Header altered = header;
    std::ranges::copy(std::array<std::uint8_t, VEHICLES>{11, 255, 101, 0xFF, 0xFF}, altered.trailing.end() - FROM_END);
    CHECK(read(altered).vehicles == wh::sim::VehicleSetup{.vehicles = wh::sim::MOST_VEHICLES,
                                                          .guns = wh::sim::MOST_VEHICLES,
                                                          .drop_percent = 100,
                                                          .left_out = EVERY_KIND});

    // Cut short, and in the version before them, there are none.
    altered = header;
    altered.trailing.resize(altered.trailing.size() - 2);
    CHECK(read(altered).vehicles == wh::sim::VehicleSetup{});
    CHECK(read(altered).on);
    altered = header;
    altered.trailing[4] = 8;
    CHECK(read(altered).vehicles == wh::sim::VehicleSetup{});
    CHECK_FALSE(wh::match_setup::command_stream(20, altered).own_commands);
}
