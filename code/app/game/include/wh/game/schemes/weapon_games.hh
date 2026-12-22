// SPDX-License-Identifier: GPL-3.0-or-later
// The weapons of each Worms game, for a match with any of the games' weapons
// together: the scheme says how many of each weapon there are, and the games
// chosen say which weapons are in the match at all.
#pragma once

#include <wh/game/schemes/match_scheme.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/bt_match.hh>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace wh::game {

// In the order they came out.
enum class WormsGame : std::uint8_t {
    WORMS,
    DIRECTORS_CUT,
    WORMS2,
    ARMAGEDDON,
    WORLD_PARTY,
    OPEN_WARFARE2,
    RELOADED,
    BATTLE_ISLANDS,
    REVOLUTION,
    WORMS3,
    CLAN_WARS,
    WORMS4,
    WMD,
};

inline constexpr std::size_t WORMS_GAME_COUNT = 13;

[[nodiscard]] std::string_view worms_game_name(WormsGame game);

// Whether the game had the weapon, by the lists of each game's weapons. A
// weapon of another name counts where it does the same: the Poison Gun is the
// Gas Pump, the Mole the Mole Bomb. Skip Go and Surrender are every game's.
[[nodiscard]] bool had_weapon(WormsGame game, ids::Weapon weapon);

// How many of Bait & Tackle's own weapons, which WA never had, are the game's.
[[nodiscard]] std::size_t bt_weapons_of(WormsGame game);

// The games whose weapons are in a match: every one of them to begin with,
// which leaves each scheme as it is. One is always chosen.
class WeaponGames {
public:
    WeaponGames();

    [[nodiscard]] bool chosen(WormsGame game) const;
    // Every game chosen: the scheme's own weapons, all of them.
    [[nodiscard]] bool every() const;
    // Whether one of the games chosen had the weapon.
    [[nodiscard]] bool has(ids::Weapon weapon) const;

    // The game chosen, or not any more: false, and nothing changed, for the
    // last one chosen.
    bool turn(WormsGame game);
    // The game alone chosen, or, when it was already, every one of them.
    void turn_only(WormsGame game);

    bool operator==(const WeaponGames&) const = default;

private:
    std::array<bool, WORMS_GAME_COUNT> chosen_{};
};

// `scheme` with only the weapons of `games`: any other starts with none and
// comes in no crate. Without Armageddon no utility crate falls either, as
// what they hold is its own. The scheme itself while nothing in it changes;
// else a CUSTOM one, as its bytes are no built-in's.
[[nodiscard]] MatchScheme scheme_of_games(const MatchScheme& scheme, const WeaponGames& games);

// Bait & Tackle's weapons likewise.
[[nodiscard]] std::array<sim::BtWeaponRow, ids::BT_WEAPON_COUNT> bt_rows_of_games(
    const std::array<sim::BtWeaponRow, ids::BT_WEAPON_COUNT>& rows, const WeaponGames& games);

}  // namespace wh::game
