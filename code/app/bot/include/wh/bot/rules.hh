// SPDX-License-Identifier: GPL-3.0-or-later
// wh::bot -- the rules players agree on for a scheme and the game does not
// know: a Shopper's crate before the attack, a BnG's grenade that must not
// come to rest. A set of rules is plain values, and a turn keeps or breaks
// them by its record (turn_record.hh). The items that only move the worm and
// the utilities are never refused.
#pragma once

#include <wh/bot/plan.hh>
#include <wh/bot/turn_record.hh>
#include <wh/sim/state/crate_kind.hh>
#include <wh/sim/state/match_state.hh>

#include <cstdint>
#include <optional>
#include <vector>

namespace wh::bot {

// The crate a turn takes before it may attack.
enum class CrateFirst : std::uint8_t {
    NOT_ASKED,
    // A weapon crate; a utility crate and what a team's last worm left count
    // as one too.
    WEAPON,
    HEALTH,
};

// Whom a turn may hurt, with three sides or more alive as it begins. Allied
// teams are one side. Others may be hurt with the one the rule asks for.
enum class Target : std::uint8_t {
    ANYONE,
    // The side with the most health, the turn's own left out; any of those
    // level.
    LEADER,
    // Not the side with the least health alone.
    NOT_LAST,
};

// The rules a turn keeps to: none, as it stands.
struct RuleSet {
    CrateFirst crate = CrateFirst::NOT_ASKED;
    // Attack from the Ninja Rope or the Parachute, with the weapons that can
    // be used there; the others (the guns, the Flame Thrower, close combat)
    // from anywhere.
    bool from_rope = false;
    Target target = Target::ANYONE;
    // The worm never crosses the middle of the map to the others' side.
    bool own_side = false;
    // A thrown bomb does not come to rest before it goes off.
    bool no_sitters = false;
    // No bazooka shot nearly straight at a worm.
    bool no_straight_bazooka = false;
    // No teleport next to an enemy worm.
    bool no_close_teleport = false;
    // The fuses a thrown bomb may have, 0 for any: the shortest, and the
    // longest without low gravity or full bounce.
    std::int32_t shortest_fuse_ms = 0;
    std::int32_t longest_fuse_ms = 0;

    [[nodiscard]] bool any() const { return *this != RuleSet{}; }

    friend bool operator==(const RuleSet&, const RuleSet&) = default;
};

// The schemes whose rules the bot knows.
enum class SchemeRules : std::uint8_t {
    NONE,
    SHOPPER,
    ROPER,
    FORT,
    BNG,
};

[[nodiscard]] RuleSet rules_of(SchemeRules scheme);

// A rule a turn broke.
enum class Breach : std::uint8_t {
    NO_CRATE,
    NOT_FROM_ROPE,
    NOT_THE_LEADER,
    ONLY_THE_LAST,
    OVER_THE_MIDDLE,
    SITTER,
    STRAIGHT_BAZOOKA,
    CLOSE_TELEPORT,
    FUSE,
};

// A thrown bomb at rest this long before it goes off is a sitter: about a
// quarter of a second.
inline constexpr std::int32_t SITTER_FRAMES = 13;
// A bazooka's flight is straight where it stays within this share of its
// length, one in this many, of the line from its first place to its last: on
// level ground, a shot aimed about 20 degrees up or less.
inline constexpr std::int32_t STRAIGHT_SHARE = 11;
// A flight that ends this near an enemy worm was aimed at it, in pixels.
inline constexpr std::int32_t AIMED_AT = 60;
// A teleport this near an enemy worm, or nearer, is next to it, in pixels.
inline constexpr std::int32_t CLOSE_TELEPORT = 60;

// The first rule of `rules` that the turn of `record`, `after` the match it
// left, broke; none for a turn that kept them all. A turn part played may
// be asked too: what it has not done it has not broken.
[[nodiscard]] std::optional<Breach> breach(const RuleSet& rules, const TurnRecord& record,
                                           const sim::MatchState& after);

// Whether a turn with `weapon` attacks: the weapons that hurt, the Mine too.
[[nodiscard]] bool is_attack(Weapon weapon);

// Whether `weapon` can be used from the Ninja Rope or the Parachute.
[[nodiscard]] bool usable_hanging(const sim::MatchState& state, Weapon weapon);

// Whether a crate of `kind` is one `first` asks for.
[[nodiscard]] bool asked_for(CrateFirst first, sim::CrateKind kind);

// The crates on the map that `first` asks for.
[[nodiscard]] std::vector<Place> crates_asked_for(const sim::MatchState& state, CrateFirst first);

// Whether the turn of `record` still has to take a crate before it attacks.
[[nodiscard]] bool owes_crate(const RuleSet& rules, const TurnRecord& record);

// Whether the turn of `record` may attack with `weapon` as it stands in
// `state`: from the rope or the parachute, or `hanging` false from the
// ground.
[[nodiscard]] bool may_attack(const RuleSet& rules, const TurnRecord& record, const sim::MatchState& state,
                              Weapon weapon, bool hanging);

// The teams `rules` let the turn of `record` hurt alone, the turn's own left
// out.
[[nodiscard]] std::vector<std::uint32_t> fair_targets(const RuleSet& rules, const TurnRecord& record,
                                                      const sim::MatchState& state);

// Where the living worms of those teams are.
[[nodiscard]] std::vector<Place> fair_places(const RuleSet& rules, const TurnRecord& record,
                                             const sim::MatchState& state);

}  // namespace wh::bot
