// SPDX-License-Identifier: GPL-3.0-or-later
// Worms 2's versions of WA's weapons (setup/bt_versions.hh), in a match set up
// from a scheme as the game sets one up.
#include <setup/bt_versions.hh>
#include <weapons/weapon_settings.hh>

#include <wh/ids/sprite_ids.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/setup/scheme_expansion.hh>
#include <wh/sim/setup/weapon_table.hh>
#include <wh/sim/state/air_strike.hh>
#include <wh/sim/state/match_state.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

using namespace wh::sim;
using wh::sim::setup::build_weapon_table;
using wh::sim::setup::MatchRequest;
using wh::sim::setup::PreMatch;

namespace {

// The scheme's weapons are rows of four bytes, the second the power, whose
// third setting is 100 %.
constexpr std::size_t FIRST_POWER = 0x25;
constexpr std::size_t POWER_ROWS = 45;
constexpr std::size_t ROW_SIZE = 4;
constexpr std::uint8_t FULL_POWER = 2;
constexpr std::uint8_t LOWER_POWER = 1;

// A match of logic version 500 whose weapons are at `power`.
std::unique_ptr<MatchState> match_with(bool bt, const BtVersions& versions, std::uint8_t power = FULL_POWER) {
    const auto before = std::make_unique<PreMatch>();
    before->settings.logic_version = 500;
    for (std::size_t row = 0; row < POWER_ROWS; ++row) {
        before->scheme[FIRST_POWER + (row * ROW_SIZE)] = power;
    }

    REQUIRE(setup::expand_scheme(MatchRequest{}, *before));
    auto match = std::make_unique<MatchState>();
    match->setup.bt.on = bt;
    match->setup.bt.versions = versions;
    REQUIRE(build_weapon_table(before->settings, *match));
    return match;
}

BtVersions all_worms2() {
    BtVersions versions{};
    versions.fill(WeaponVersion::WORMS2);
    return versions;
}

ShotSet shots_of(const MatchState& match, Weapon kind) {
    return weapon_settings<LaunchSettings>(weapon_def(match.setup, kind)).shots;
}

ShotConfig drop_of(const MatchState& match, Weapon kind) {
    return drop_shots(strike_settings(weapon_def(match.setup, kind))).first_shot;
}

}  // namespace

TEST_CASE("Worms 2's seven weapons have the numbers of its weapon files", "[setup][bt weapons]") {
    const auto wa = match_with(true, {});
    const auto worms2 = match_with(true, all_worms2());

    const ShotSet wa_mortar = shots_of(*wa, Weapon::MORTAR);
    CHECK(wa_mortar.first_shot.explosion_size == 15);
    CHECK(wa_mortar.fragments[fragment::SPEED_PERCENT] == 20);
    const ShotSet mortar = shots_of(*worms2, Weapon::MORTAR);
    CHECK(mortar.first_shot.explosion_size == 20);
    CHECK(mortar.first_shot.explosion_push_percent == 25);
    CHECK(mortar.first_shot.explosion_drop_percent == 25);
    CHECK(mortar.second_shot.explosion_size == 20);
    CHECK(mortar.fragments[fragment::COUNT] == wa_mortar.fragments[fragment::COUNT]);
    CHECK(mortar.fragments[fragment::SPEED_PERCENT] == 10);
    CHECK(mortar.fragments[fragment::TURN_DEGREES] == 45);

    const auto torch = [](const MatchState& match) {
        return weapon_settings<ToolSettings>(weapon_def(match.setup, Weapon::BLOW_TORCH));
    };
    CHECK(torch(*wa).degrees == 15);
    CHECK(torch(*worms2).degrees == 30);
    CHECK(torch(*worms2).damage == torch(*wa).damage);

    CHECK(drop_of(*wa, Weapon::POSTAL_STRIKE).explosion_drop_percent == 0);
    CHECK(drop_of(*worms2, Weapon::POSTAL_STRIKE).explosion_drop_percent == 10);
    CHECK(drop_of(*worms2, Weapon::POSTAL_STRIKE).explosion_push_percent == 100);

    CHECK(shots_of(*wa, Weapon::SUPER_BANANA).first_shot.explosion_push_percent == 100);
    CHECK(shots_of(*worms2, Weapon::SUPER_BANANA).first_shot.explosion_push_percent == 150);
    CHECK(shots_of(*worms2, Weapon::SUPER_BANANA).first_shot.explosion_drop_percent == 75);

    CHECK(shots_of(*wa, Weapon::MING_VASE).second_shot.explosion_size == 75);
    CHECK(shots_of(*worms2, Weapon::MING_VASE).second_shot.explosion_size == 50);
    CHECK(shots_of(*worms2, Weapon::MING_VASE).first_shot.explosion_size == 75);

    CHECK(drop_of(*worms2, Weapon::SHEEP_STRIKE).sprite == std::to_underlying(wh::ids::Sprite::SHEEPFAL));
    CHECK(drop_of(*worms2, Weapon::SHEEP_STRIKE).trail_kind == 0);
    CHECK(drop_of(*worms2, Weapon::SHEEP_STRIKE).explosion_size == drop_of(*wa, Weapon::SHEEP_STRIKE).explosion_size);

    const auto poison = [](const MatchState& match) {
        return weapon_settings<NuclearTestSettings>(weapon_def(match.setup, Weapon::NUCLEAR_BOMB));
    };
    CHECK(poison(*wa).poison != 0);
    CHECK(poison(*worms2).poison == 0);
    CHECK(poison(*worms2).water_rise == poison(*wa).water_rise);
}

TEST_CASE("a Worms 2 weapon keeps the scheme's power", "[setup][bt weapons]") {
    const auto wa = match_with(true, {}, LOWER_POWER);
    const auto worms2 = match_with(true, all_worms2(), LOWER_POWER);
    const std::int32_t size = shots_of(*wa, Weapon::MORTAR).first_shot.explosion_size;
    REQUIRE(size > 0);
    CHECK(size < 15);
    CHECK(shots_of(*worms2, Weapon::MORTAR).first_shot.explosion_size == size * 20 / 15);
}

TEST_CASE("each weapon's version is chosen on its own, and no other weapon changes", "[setup][bt weapons]") {
    const auto wa = match_with(true, {});
    for (std::size_t chosen = 0; chosen < VERSIONED_WEAPONS.size(); ++chosen) {
        BtVersions versions{};
        versions.at(chosen) = WeaponVersion::WORMS2;
        const auto match = match_with(true, versions);
        for (std::size_t kind = 0; kind < WEAPON_COUNT; ++kind) {
            CAPTURE(chosen, kind);
            const bool changed = kind == wh::ids::weapon_index(VERSIONED_WEAPONS.at(chosen));
            CHECK((match->setup.weapons.at(kind) != wa->setup.weapons.at(kind)) == changed);
        }
    }
}

TEST_CASE("a WA match has WA's weapons, whatever versions are chosen", "[setup][bt weapons]") {
    const auto plain = match_with(false, {});
    const auto chosen = match_with(false, all_worms2());
    CHECK(std::ranges::equal(plain->setup.weapons, chosen->setup.weapons));
}

TEST_CASE("a match counts the shots of some of WA's weapons, and a count of 0 is WA's", "[setup][bt weapons]") {
    const auto counted = [](const wh::sim::BtCounts& counts) {
        auto match = match_with(true, {});
        wh::sim::setup::weapon_defaults::apply_counts(match->setup.weapons, counts);
        return match;
    };
    const auto wa = match_with(true, {});
    CHECK(std::ranges::equal(counted({})->setup.weapons, wa->setup.weapons));

    const auto worms2 = counted({3, 2, 3, 6, 10});
    const auto shots = [](const MatchState& match, Weapon weapon) {
        return weapon_def(match.setup, weapon).shot_limit;
    };
    CHECK(shots(*wa, Weapon::CLUSTER_BOMB) == 1);
    CHECK(shots(*worms2, Weapon::CLUSTER_BOMB) == 3);
    CHECK(shots(*worms2, Weapon::PETROL_BOMB) == 2);
    CHECK(shots(*worms2, Weapon::BLOW_TORCH) == 3);
    const auto bullets = [](const MatchState& match, Weapon weapon) {
        return weapon_settings<wh::sim::GunSettings>(weapon_def(match.setup, weapon)).burst;
    };
    CHECK(bullets(*worms2, Weapon::HANDGUN) == 6);
    CHECK(bullets(*wa, Weapon::MINIGUN) == 20);
    CHECK(bullets(*worms2, Weapon::MINIGUN) == 10);
    CHECK(shots(*worms2, Weapon::MINIGUN) == 1);
}
