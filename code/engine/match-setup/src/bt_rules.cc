// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/match_setup/bt_rules.hh>

#include <algorithm>
#include <array>
#include <cstddef>

namespace wh::match_setup {

namespace {

namespace setup = sim::setup;

// The mark, then a version byte, the choice's flag byte and its Sentry Guns
// on land as 32 bits. From version 2 a byte follows, 1 when the choice names
// its rows, and then each kind's ammunition and delay as 32 bits each, and
// from version 3 its crates as 32 bits after them. Version 4 ends with a byte
// for each of WA's weapons that has another version, 1 for Worms 2's. From
// version 5 the sudden death rule follows: a byte for how it starts, one of
// flags (whether the water rises by the round, and whether B&T's own weapons
// are left out), and its turns as 32 bits. From version 6 the rows are always
// there and their byte is how many: the kinds come one after another in their
// order, so a later build with more kinds reads the first ones and knows the
// rest were not in the match. Its last are a byte for each of WA's weapons
// whose shots a match can count, 0 for WA's count. The versions before it had
// the first eight kinds, which a choice naming no rows stocked as
// bt_starting_rows() does. Version 7 ends with crafting: a byte for the parts
// each alliance starts with and one for the crates of parts, each a
// PartSupply. Version 8 has a byte there for each weapon that has another
// version in W.M.D, 1 for that one, then crafting: a byte for whether it is on,
// and version 7's two. Version 9 ends with the vehicles: a byte each for how
// many vehicles and mounted guns stand on the map and for the chance of one
// from the sky, and two for the kinds left out, a bit each. Version 10 ends
// with crafting's pace, a CraftingPace: the versions before it all waited a
// turn. Bytes of version 1 or 2 have no crates: they read as 0, so no kind
// comes in a crate, as when they were made. Every number is least significant
// byte first.
constexpr std::array<std::uint8_t, 4> MARK{'B', '&', 'T', 0};
constexpr std::uint8_t FIRST_VERSION = 1;
constexpr std::uint8_t ROWS_VERSION = 2;
constexpr std::uint8_t CRATES_VERSION = 3;
constexpr std::uint8_t VERSIONS_VERSION = 4;
constexpr std::uint8_t RULE_VERSION = 5;
constexpr std::uint8_t COUNTED_VERSION = 6;
constexpr std::uint8_t CRAFTING_VERSION = 7;
constexpr std::uint8_t WMD_VERSION = 8;
constexpr std::uint8_t VEHICLES_VERSION = 9;
constexpr std::uint8_t PACE_VERSION = 10;
constexpr std::uint8_t VERSION = PACE_VERSION;
constexpr std::size_t FIRST_KINDS = 8;
constexpr std::size_t WMD_VERSIONS = sim::VERSIONED_WEAPONS.size() - sim::WORMS2_VERSIONS;
constexpr std::size_t FIRST_SIZE = MARK.size() + 1 + 1 + 4;
constexpr std::size_t WORD = 4;
constexpr std::size_t RULE_SIZE = 1 + 1 + WORD;
constexpr std::size_t CRAFTING_SIZE = 1 + 1;
constexpr std::size_t VEHICLES_SIZE = 1 + 1 + 1 + 2;
constexpr std::int32_t MOST_PERCENT = 100;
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

// How many rows the bytes keep: 0 when they name none or end first.
std::size_t rows_kept(std::span<const std::uint8_t> bytes, std::uint8_t version) {
    if (version < ROWS_VERSION || bytes.size() <= FIRST_SIZE) {
        return 0;
    }

    if (version >= COUNTED_VERSION) {
        return bytes[FIRST_SIZE];
    }

    return bytes[FIRST_SIZE] != 0 ? FIRST_KINDS : 0;
}

// The first `count` kinds' rows, which the bytes hold in whole.
Rows rows_of(std::span<const std::uint8_t> bytes, std::uint8_t version, std::size_t count) {
    const std::size_t row_words = version >= CRATES_VERSION ? ROW_WORDS : OLD_ROW_WORDS;
    Rows rows{};
    std::size_t at = FIRST_SIZE + 1;
    for (sim::BtWeaponRow& row : std::span(rows).first(count)) {
        row.ammo = word_at(bytes, at);
        row.delay = word_at(bytes, at + WORD);
        row.crates = version >= CRATES_VERSION ? word_at(bytes, at + (2 * WORD)) : 0;
        at += row_words * WORD;
    }

    return rows;
}

// The rows a choice of an older version that names none was played with.
Rows first_starting_rows(std::uint8_t version) {
    Rows rows = setup::bt_starting_rows();
    std::ranges::fill(std::span(rows).subspan(FIRST_KINDS), sim::BtWeaponRow{});
    if (version < CRATES_VERSION) {
        for (sim::BtWeaponRow& row : rows) {
            row.crates = 0;
        }
    }

    return rows;
}

// Where the versions start, after `rows` rows.
std::size_t versions_at(std::size_t rows) { return FIRST_SIZE + 1 + (rows * ROW_WORDS * WORD); }

// And the shots, after Worms 2's versions and the rule.
std::size_t shots_at(std::size_t rows) { return versions_at(rows) + sim::WORMS2_VERSIONS + RULE_SIZE; }

// Takes `count` versions from the bytes at `at` into `versions` from `first`:
// WA's where the bytes end first.
void take_versions(std::span<const std::uint8_t> bytes, std::size_t at, std::size_t first, std::size_t count,
                   sim::BtVersions& versions) {
    if (bytes.size() < at + count) {
        return;
    }

    for (std::size_t index = 0; index < count; ++index) {
        if (bytes[at + index] == 1) {
            versions.at(first + index) = sim::VERSIONED_WEAPONS.at(first + index).other;
        }
    }
}

// The sudden death rule and the weapons' flag, after the versions, taken into
// `choice`: WA's rule, and the weapons in, where the bytes end first or name a
// start this build doesn't know.
void take_rule(std::span<const std::uint8_t> bytes, std::size_t rows, setup::BtChoice& choice) {
    const std::size_t at = versions_at(rows) + sim::WORMS2_VERSIONS;
    if (bytes.size() < at + RULE_SIZE || bytes[at] >= sim::SUDDEN_DEATH_STARTS) {
        return;
    }

    choice.weapons = (bytes[at + 1] & NO_WEAPONS) == 0;
    choice.sudden_death = {.start = static_cast<sim::SuddenDeathStart>(bytes[at]),
                           .turns = word_at(bytes, at + 2),
                           .water_by_round = (bytes[at + 1] & WATER_BY_ROUND) != 0};
}

// The shots of WA's weapons, after the rule; WA's where the bytes end first.
sim::BtCounts counts_of(std::span<const std::uint8_t> bytes, std::size_t rows) {
    sim::BtCounts counts{};
    const std::size_t at = shots_at(rows);
    if (bytes.size() >= at + counts.size()) {
        std::ranges::copy(bytes.subspan(at, counts.size()), counts.begin());
    }

    return counts;
}

// A supply as its byte; one no version writes is the setup's own.
sim::PartSupply supply_of(std::uint8_t byte) {
    return byte < sim::PART_SUPPLIES ? static_cast<sim::PartSupply>(byte) : sim::PartSupply::SOME;
}

// Crafting's two supplies at `at`; off where the bytes end first.
sim::CraftingSetup crafting_of(std::span<const std::uint8_t> bytes, std::size_t at) {
    if (bytes.size() < at + CRAFTING_SIZE) {
        return {};
    }

    return {.on = true, .starting_parts = supply_of(bytes[at]), .part_crates = supply_of(bytes[at + 1])};
}

// Crafting's pace at `at`: a turn's wait where the bytes end first, and for
// one no version writes.
sim::CraftingPace pace_of(std::span<const std::uint8_t> bytes, std::size_t at) {
    return bytes.size() > at && bytes[at] < sim::CRAFTING_PACES ? static_cast<sim::CraftingPace>(bytes[at])
                                                                : sim::CraftingPace::WAIT_A_TURN;
}

// The vehicles at `at`, no more than a match may have; none where the bytes
// end first.
sim::VehicleSetup vehicles_of(std::span<const std::uint8_t> bytes, std::size_t at) {
    if (bytes.size() < at + VEHICLES_SIZE) {
        return {};
    }

    constexpr std::uint32_t KINDS = (1U << sim::VEHICLE_KINDS) - 1;
    const std::uint32_t left_out = std::uint32_t{bytes[at + 3]} | (std::uint32_t{bytes[at + 4]} << 8);
    return {.vehicles = std::min(std::int32_t{bytes[at]}, sim::MOST_VEHICLES),
            .guns = std::min(std::int32_t{bytes[at + 1]}, sim::MOST_VEHICLES),
            .drop_percent = std::min(std::int32_t{bytes[at + 2]}, MOST_PERCENT),
            .left_out = left_out & KINDS};
}

}  // namespace

std::vector<std::uint8_t> bt_rules_bytes(const setup::BtChoice& choice) {
    std::vector<std::uint8_t> bytes(MARK.begin(), MARK.end());
    bytes.push_back(VERSION);
    bytes.push_back(static_cast<std::uint8_t>(choice.on));
    push_word(bytes, choice.sentry_guns_on_land);
    const Rows rows = choice.rows.value_or(setup::bt_starting_rows());
    bytes.push_back(static_cast<std::uint8_t>(rows.size()));
    for (const sim::BtWeaponRow& row : rows) {
        push_word(bytes, row.ammo);
        push_word(bytes, row.delay);
        push_word(bytes, row.crates);
    }

    const auto push_versions = [&](std::size_t first, std::size_t count) {
        for (std::size_t index = first; index < first + count; ++index) {
            bytes.push_back(choice.versions.at(index) == sim::VERSIONED_WEAPONS.at(index).other ? 1 : 0);
        }
    };
    push_versions(0, sim::WORMS2_VERSIONS);

    bytes.push_back(static_cast<std::uint8_t>(choice.sudden_death.start));
    bytes.push_back(static_cast<std::uint8_t>((choice.sudden_death.water_by_round ? WATER_BY_ROUND : 0) |
                                              (choice.weapons ? 0 : NO_WEAPONS)));
    push_word(bytes, choice.sudden_death.turns);
    bytes.insert(bytes.end(), choice.counts.begin(), choice.counts.end());
    push_versions(sim::WORMS2_VERSIONS, WMD_VERSIONS);
    bytes.push_back(static_cast<std::uint8_t>(choice.crafting.on));
    bytes.push_back(choice.crafting.on ? static_cast<std::uint8_t>(choice.crafting.starting_parts) : std::uint8_t{0});
    bytes.push_back(choice.crafting.on ? static_cast<std::uint8_t>(choice.crafting.part_crates) : std::uint8_t{0});
    bytes.push_back(static_cast<std::uint8_t>(choice.vehicles.vehicles));
    bytes.push_back(static_cast<std::uint8_t>(choice.vehicles.guns));
    bytes.push_back(static_cast<std::uint8_t>(choice.vehicles.drop_percent));
    bytes.push_back(static_cast<std::uint8_t>(choice.vehicles.left_out));
    bytes.push_back(static_cast<std::uint8_t>(choice.vehicles.left_out >> 8));
    bytes.push_back(choice.crafting.on ? static_cast<std::uint8_t>(choice.crafting.pace) : std::uint8_t{0});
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

    const std::size_t rows = rows_kept(bytes, version);
    if (rows > sim::BT_WEAPON_COUNT) {
        return {};
    }

    const std::size_t row_words = version >= CRATES_VERSION ? ROW_WORDS : OLD_ROW_WORDS;
    const bool rows_held = rows != 0 && bytes.size() >= FIRST_SIZE + 1 + (rows * row_words * WORD);
    if (version >= COUNTED_VERSION && !rows_held) {
        return {};
    }

    setup::BtChoice choice{.on = bytes[MARK.size() + 1] != 0,
                           .sentry_guns_on_land = word_at(bytes, MARK.size() + 2),
                           .rows = rows_held ? rows_of(bytes, version, rows) : first_starting_rows(version)};
    if (version >= VERSIONS_VERSION) {
        take_versions(bytes, versions_at(rows), 0, sim::WORMS2_VERSIONS, choice.versions);
    }

    if (version >= RULE_VERSION) {
        take_rule(bytes, rows, choice);
    }

    if (version >= COUNTED_VERSION) {
        choice.counts = counts_of(bytes, rows);
    }

    const std::size_t after_shots = shots_at(rows) + choice.counts.size();
    if (version == CRAFTING_VERSION) {
        choice.crafting = crafting_of(bytes, after_shots);
    } else if (version >= WMD_VERSION) {
        take_versions(bytes, after_shots, sim::WORMS2_VERSIONS, WMD_VERSIONS, choice.versions);
        const std::size_t at = after_shots + WMD_VERSIONS;
        if (bytes.size() > at && bytes[at] != 0) {
            choice.crafting = crafting_of(bytes, at + 1);
        }

        if (version >= VEHICLES_VERSION) {
            choice.vehicles = vehicles_of(bytes, at + 1 + CRAFTING_SIZE);
        }

        if (version >= PACE_VERSION && choice.crafting.on) {
            choice.crafting.pace = pace_of(bytes, at + 1 + CRAFTING_SIZE + VEHICLES_SIZE);
        }
    }

    return choice;
}

}  // namespace wh::match_setup
