// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/assets/game_files/scheme.hh>
#include <wh/game/match/bot_rules.hh>
#include <wh/game/schemes/match_scheme.hh>

#include <support/builtin_schemes_program.hh>
#include <support/league_schemes.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <optional>
#include <utility>

using wh::assets::SchemeBody;
using wh::assets::SchemeOption;
using wh::assets::SchemeWeapon;
using wh::game::bot_rules_like;
using wh::game::BotRules;
using wh::game::MatchScheme;
using wh::testing::bng_scheme;
using wh::testing::league_scheme;
using wh::testing::roper_scheme;
using wh::testing::set_option;
using wh::testing::set_stock;
using wh::testing::UNLIMITED_AMMO;

namespace {

std::optional<BotRules> like(const SchemeBody& body) {
    return bot_rules_like(MatchScheme(MatchScheme::CUSTOM, false, body.bytes));
}

}  // namespace

TEST_CASE("the leagues' Roper settings are a Roper's, however many rounds win, and no near ones are", "[bot-rules]") {
    SchemeBody scheme = roper_scheme();
    CHECK(like(scheme) == BotRules::ROPER);
    set_option(scheme, SchemeOption::NUMBER_OF_WINS, 7);
    CHECK(like(scheme) == BotRules::ROPER);

    for (const auto& [option, value] : {std::pair{SchemeOption::TURN_TIME, std::uint8_t{20}},
                                        std::pair{SchemeOption::INITIAL_WORM_ENERGY, std::uint8_t{150}},
                                        std::pair{SchemeOption::WEAPON_CRATE_PROBABILITY, std::uint8_t{100}},
                                        std::pair{SchemeOption::HEALTH_CRATE_PROBABILITY, std::uint8_t{0}},
                                        std::pair{SchemeOption::INDESTRUCTIBLE_LAND, std::uint8_t{0}}}) {
        CAPTURE(std::to_underlying(option));
        SchemeBody other = roper_scheme();
        set_option(other, option, value);
        CHECK_FALSE(like(other));
    }

    // One weapon more, a super weapon, or one of the five not without end.
    SchemeBody more = roper_scheme();
    set_stock(more, {SchemeWeapon::SHOTGUN}, 1);
    CHECK_FALSE(like(more));
    SchemeBody super = roper_scheme();
    super.bytes.at(wh::assets::SCHEME_SUPER_WEAPONS_OFFSET) = 1;
    CHECK_FALSE(like(super));
    SchemeBody few = roper_scheme();
    set_stock(few, {SchemeWeapon::NINJA_ROPE}, 5);
    CHECK_FALSE(like(few));
}

TEST_CASE("the leagues' BnG settings are a BnG's, and those of a scheme whose worms walk are not", "[bot-rules]") {
    CHECK(like(bng_scheme()) == BotRules::BNG);
    for (const auto& [option, value] : {std::pair{SchemeOption::ARTILLERY_MODE, std::uint8_t{0}},
                                        std::pair{SchemeOption::RETREAT_TIME, std::uint8_t{3}},
                                        std::pair{SchemeOption::HEALTH_CRATE_PROBABILITY, std::uint8_t{20}},
                                        std::pair{SchemeOption::UTILITY_CRATE_PROBABILITY, std::uint8_t{20}},
                                        std::pair{SchemeOption::INDESTRUCTIBLE_LAND, std::uint8_t{1}}}) {
        CAPTURE(std::to_underlying(option));
        SchemeBody other = bng_scheme();
        set_option(other, option, value);
        CHECK_FALSE(like(other));
    }

    SchemeBody few = bng_scheme();
    set_stock(few, {SchemeWeapon::GRENADE}, 5);
    CHECK_FALSE(like(few));
}

TEST_CASE("a Shopper's settings, a game's own scheme's and none at all name no scheme", "[bot-rules]") {
    SchemeBody shopper = league_scheme();
    set_option(shopper, SchemeOption::WEAPON_CRATE_PROBABILITY, 100);
    set_option(shopper, SchemeOption::INDESTRUCTIBLE_LAND, 1);
    set_stock(shopper, {SchemeWeapon::NINJA_ROPE}, UNLIMITED_AMMO);
    CHECK_FALSE(like(shopper));
    CHECK_FALSE(bot_rules_like(MatchScheme(wh::assets::test::made_builtin_schemes())));
    CHECK_FALSE(bot_rules_like(MatchScheme()));
}
