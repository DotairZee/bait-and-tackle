// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/match_setup/bt_rules.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

namespace wh::match_setup {

namespace {

namespace setup = sim::setup;

// The mark, then a version byte, the choice's flag byte and its Sentry Guns
// on land as 32 bits. From version 2 a byte follows, 1 when the choice names
// its rows, and then each kind's ammunition and delay as 32 bits each, and
// from version 3 its crates as 32 bits after them. Version 4 ends with a byte
// for each of WA's weapons that has another version, 1 for Worms 2's. Bytes of
// version 1 or 2 have no crates: they read as 0, so no kind comes in a crate,
// as when they were made. From version 5 the sudden death rule follows: a byte
// for how it starts, one of flags (whether the water rises by the round, and
// whether B&T's own weapons are left out), and its turns as 32 bits. Every
// number is least significant byte first.
constexpr std::array<std::uint8_t, 4> MARK{'B', '&', 'T', 0};
constexpr std::uint8_t FIRST_VERSION = 1;
constexpr std::uint8_t ROWS_VERSION = 2;
constexpr std::uint8_t CRATES_VERSION = 3;
constexpr std::uint8_t VERSIONS_VERSION = 4;
constexpr std::uint8_t VERSION = 5;
constexpr std::size_t FIRST_SIZE = MARK.size() + 1 + 1 + 4;
constexpr std::size_t WORD = 4;
constexpr std::size_t RULE_SIZE = 1 + 1 + WORD;
constexpr std::uint8_t WATER_BY_ROUND = 1;
constexpr std::uint8_t NO_WEAPONS = 2;
constexpr std::size_t OLD_ROW_WORDS = 2;
constexpr std::size_t ROW_WORDS = 3;

using Rows = std::array<sim::BtWeaponRow, sim::BT_WEAPON_COUNT>;

void push_word(std::vector<std::uint8_t>& bytes, std::int32_t value) {
    const auto word = static_cast<std::uint32_t>(value);
    for (std::size_t shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<std::uint8_t>(word >> shift));
    }
}

std::int32_t word_at(std::span<const std::uint8_t> bytes, std::size_t at) {
    std::uint32_t word = 0;
    for (std::size_t index = 0; index < WORD; ++index) {
        word |= std::uint32_t{bytes[at + index]} << (8 * index);
    }

    return static_cast<std::int32_t>(word);
}

// The rows after the byte that says whether there are any, or none when the
// choice named none or the bytes end first.
std::optional<Rows> rows_of(std::span<const std::uint8_t> bytes, std::uint8_t version) {
    const std::size_t row_words = version >= CRATES_VERSION ? ROW_WORDS : OLD_ROW_WORDS;
    if (version < ROWS_VERSION || bytes.size() < FIRST_SIZE + 1 + (sim::BT_WEAPON_COUNT * row_words * WORD) ||
        bytes[FIRST_SIZE] == 0) {
        return std::nullopt;
    }

    Rows rows{};
    std::size_t at = FIRST_SIZE + 1;
    for (sim::BtWeaponRow& row : rows) {
        row.ammo = word_at(bytes, at);
        row.delay = word_at(bytes, at + WORD);
        row.crates = version >= CRATES_VERSION ? word_at(bytes, at + (2 * WORD)) : 0;
        at += row_words * WORD;
    }

    return rows;
}

// Where the versions start.
std::size_t versions_at(bool rows_named) {
    return FIRST_SIZE + 1 + (rows_named ? sim::BT_WEAPON_COUNT * ROW_WORDS * WORD : 0);
}

// The versions after the rows; WA's where the bytes end first.
sim::BtVersions versions_of(std::span<const std::uint8_t> bytes, bool rows_named) {
    sim::BtVersions versions{};
    const std::size_t at = versions_at(rows_named);
    if (bytes.size() < at + versions.size()) {
        return versions;
    }

    std::ranges::transform(bytes.subspan(at, versions.size()), versions.begin(), [](std::uint8_t version) {
        return version == 1 ? sim::WeaponVersion::WORMS2 : sim::WeaponVersion::ARMAGEDDON;
    });
    return versions;
}

// The sudden death rule and the weapons' flag, the bytes' last, taken into
// `choice`: WA's rule, and the weapons in, where the bytes end first or name a
// start this build doesn't know.
void take_rule(std::span<const std::uint8_t> bytes, bool rows_named, setup::BtChoice& choice) {
    const std::size_t at = versions_at(rows_named) + choice.versions.size();
    if (bytes.size() < at + RULE_SIZE || bytes[at] >= sim::SUDDEN_DEATH_STARTS) {
        return;
    }

    choice.weapons = (bytes[at + 1] & NO_WEAPONS) == 0;
    choice.sudden_death = {.start = static_cast<sim::SuddenDeathStart>(bytes[at]),
                           .turns = word_at(bytes, at + 2),
                           .water_by_round = (bytes[at + 1] & WATER_BY_ROUND) != 0};
}

}  // namespace

std::vector<std::uint8_t> bt_rules_bytes(const setup::BtChoice& choice) {
    std::vector<std::uint8_t> bytes(MARK.begin(), MARK.end());
    bytes.push_back(VERSION);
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

    for (const sim::WeaponVersion version : choice.versions) {
        bytes.push_back(version == sim::WeaponVersion::WORMS2 ? 1 : 0);
    }

    bytes.push_back(static_cast<std::uint8_t>(choice.sudden_death.start));
    bytes.push_back(static_cast<std::uint8_t>((choice.sudden_death.water_by_round ? WATER_BY_ROUND : 0) |
                                              (choice.weapons ? 0 : NO_WEAPONS)));
    push_word(bytes, choice.sudden_death.turns);
    return bytes;
}

setup::BtChoice bt_choice_of(std::span<const std::uint8_t> bytes) {
    if (bytes.size() < FIRST_SIZE || !std::ranges::equal(bytes.first(MARK.size()), MARK)) {
        return {};
    }

    const std::uint8_t version = bytes[MARK.size()];
    if (version < FIRST_VERSION || version > VERSION) {
        return {};
    }

    setup::BtChoice choice{.on = bytes[MARK.size() + 1] != 0,
                           .sentry_guns_on_land = word_at(bytes, MARK.size() + 2),
                           .rows = rows_of(bytes, version)};
    const bool rows_named = bytes.size() > FIRST_SIZE && bytes[FIRST_SIZE] != 0;
    if (version >= VERSION) {
        take_rule(bytes, rows_named, choice);
    }

    if (version >= VERSIONS_VERSION) {
        choice.versions = versions_of(bytes, rows_named);
    } else if (version < CRATES_VERSION && !choice.rows) {
        // Made before crates, and naming no rows: the stock it started with,
        // and no kind in a crate.
        choice.rows = setup::bt_starting_rows();
        for (sim::BtWeaponRow& row : *choice.rows) {
            row.crates = 0;
        }
    }

    return choice;
}

}  // namespace wh::match_setup
