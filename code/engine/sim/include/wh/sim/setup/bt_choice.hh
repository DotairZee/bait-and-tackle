// SPDX-License-Identifier: GPL-3.0-or-later
// What the front end chose of Bait & Tackle's own for a match: whether it is a
// Bait & Tackle match at all, whether it has B&T's weapons, how many Sentry
// Guns stand on the land at the start, each kind's ammunition, delay and
// crates, which of WA's weapons play as Worms 2's, how often some of them
// fire, and when sudden death starts. A WA match chooses nothing here.
#pragma once

#include <wh/sim/state/match_setup.hh>

#include <array>
#include <cstdint>
#include <optional>

namespace wh::sim::setup {

struct BtChoice {
    bool on = false;
    std::int32_t sentry_guns_on_land = 0;
    // Each kind's ammunition, delay and crates, the same for every alliance;
    // none for bt_starting_rows().
    std::optional<std::array<BtWeaponRow, BT_WEAPON_COUNT>> rows{};
    BtVersions versions{};
    BtCounts counts{};
    // Whether B&T's own weapons are in: off, no kind has ammunition or comes in
    // a crate, whatever the rows say, and WA's weapons are WA's, for a match
    // that is B&T's by its rules alone.
    bool weapons = true;
    SuddenDeathRule sudden_death{};

    friend bool operator==(const BtChoice&, const BtChoice&) = default;
};

// Each Bait & Tackle kind's ammunition, delay and crates as a match starts
// when the choice names none. A super weapon's stock is small and comes late, as WA's
// super weapons' do.
[[nodiscard]] std::array<BtWeaponRow, BT_WEAPON_COUNT> bt_starting_rows();

// Lays the choice over a match's setup before its data is finalized: a
// Bait & Tackle match gets its rows and its Sentry Guns on land; a WA match
// is left as it is.
void apply_bt_choice(MatchSetup& setup, const BtChoice& choice);

}  // namespace wh::sim::setup
