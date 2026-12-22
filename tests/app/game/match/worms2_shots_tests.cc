// SPDX-License-Identifier: GPL-3.0-or-later
// A turn in which one of WA's weapons fires as often as Worms 2 lets it,
// played with the keys: the test folder's match of two teams of two worms,
// its match input read as the app's match reads a local player's.
#include <wh/bot/hands.hh>
#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/rehearsal.hh>
#include <wh/controls/actions/action_reader.hh>
#include <wh/controls/commands/match_input.hh>
#include <wh/controls/devices/devices.hh>
#include <wh/controls/events/key.hh>
#include <wh/controls/profile/default_bindings.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/setup/bt_choice.hh>
#include <wh/sim/state/bt_match.hh>
#include <wh/sim/state/match_state.hh>
#include <wh/sim/state/worm.hh>
#include <wh/sim/state/worm_state.hh>

#include <support/synthetic_match.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <vector>

using wh::bot::Hands;
using wh::bot::Plan;
using wh::bot::Rehearsal;
using wh::bot::Step;
using wh::bot::Turn;
using wh::controls::Key;
using wh::ids::Weapon;
using wh::sim::WormState;

namespace {

constexpr std::uint64_t START_MS = 5000;
// More than a match takes to its first turn, and than any of these plans
// takes.
constexpr std::int32_t MOST_FRAMES = 4000;
constexpr std::int32_t STOCK = 2;

// The match on its first turn, the playing team with STOCK of `weapon`.
class FirstTurn {
public:
    FirstTurn(Weapon weapon, const wh::sim::BtCounts& counts)
        : synthetic_({.bt = {.on = true, .counts = counts}, .sprite_rate = wh::testing::QUICK_SPRITES})
        , weapon_(weapon) {
        for (auto& inventory : synthetic_.built->state.data.teams.inventories) {
            inventory.counts.at(wh::ids::weapon_index(weapon)) = STOCK;
            inventory.flags.at(wh::ids::weapon_index(weapon)) = 0;
        }

        wh::controls::MatchInput input(
            wh::controls::ActionReader(wh::controls::EdgeModel::WA, wh::controls::default_bindings()));
        input.set_own_panel(true);
        input.set_mouse_bound(true);
        const wh::controls::Devices devices;
        live_ = std::make_unique<Rehearsal>(
            wh::bot::Moment{.state = synthetic_.built->state, .input = input, .devices = devices, .now_ms = START_MS});
        Hands idle({}, {});
        for (std::int32_t frame = 0; frame < MOST_FRAMES && wh::bot::playing_team(state()) == 0; ++frame) {
            live_->frame(idle);
        }

        turn_ = wh::bot::turn_of(state());
        REQUIRE(turn_.team != 0);
    }

    // Plays `steps`; false when the hands stopped at one.
    bool play(const std::vector<Step>& steps) {
        Hands hands(Plan{.steps = steps, .words = "shots"}, turn_);
        for (std::int32_t frame = 0; frame < MOST_FRAMES && !hands.done(); ++frame) {
            live_->frame(hands);
        }

        return hands.done() && !hands.stopped();
    }

    // Plays on until the match is still and the worm may go on with its turn;
    // false when it never may.
    bool settle() {
        Hands idle({}, {});
        for (std::int32_t frame = 0; frame < MOST_FRAMES; ++frame) {
            const wh::sim::Worm* const worm = wh::bot::worm_of(state(), turn_.team, turn_.worm);
            if (worm != nullptr && worm->block.turn_ending == 0) {
                return true;
            }

            live_->frame(idle);
        }

        return false;
    }

    [[nodiscard]] const wh::sim::MatchState& state() const { return live_->state(); }

    // The shots the worm fired of its weapon.
    [[nodiscard]] std::int32_t shots() const {
        const wh::sim::Worm* const worm = wh::bot::worm_of(state(), turn_.team, turn_.worm);
        REQUIRE(worm != nullptr);
        return worm->block.shots;
    }

    // The team's stock left of the weapon.
    [[nodiscard]] std::int32_t stock() const {
        return state().data.teams.inventories.at(turn_.team - 1).counts.at(wh::ids::weapon_index(weapon_));
    }

private:
    wh::testing::SyntheticMatch synthetic_;
    Weapon weapon_;
    std::unique_ptr<Rehearsal> live_;
    Turn turn_;
};

// The fire key, held as long as a thrown weapon takes to land well away from its
// worm, and let go.
constexpr std::int32_t HOLD_FRAMES = 40;
constexpr std::int32_t THROW_FRAMES = 60;

std::vector<Step> shot() { return {wh::bot::hold(Key::SPACE, HOLD_FRAMES), wh::bot::wait(THROW_FRAMES)}; }

constexpr std::int32_t AIM_UP = wh::bot::AIM_LEVEL + (45 * wh::bot::AIM_DEGREE);

}  // namespace

TEST_CASE("a turn throws three Cluster Bombs, or two Petrol Bombs, for one of the stock", "[game][bt weapons]") {
    struct Thrown {
        Weapon weapon;
        std::int32_t shots;
    };

    for (const Thrown thrown :
         {Thrown{.weapon = Weapon::CLUSTER_BOMB, .shots = 3}, Thrown{.weapon = Weapon::PETROL_BOMB, .shots = 2}}) {
        CAPTURE(wh::ids::weapon_index(thrown.weapon));
        FirstTurn turn(thrown.weapon, {3, 2, 3, 6, 20});
        REQUIRE(turn.play({wh::bot::select(thrown.weapon), wh::bot::aim(AIM_UP)}));
        for (std::int32_t fired = 1; fired < thrown.shots; ++fired) {
            CHECK(turn.play(shot()));
            CHECK(turn.shots() == fired);
            REQUIRE(turn.settle());
            CHECK(turn.stock() == STOCK);
        }

        // The last one puts the weapon away.
        static_cast<void>(turn.play(shot()));
        CHECK(turn.stock() == STOCK - 1);

        // WA's throws one.
        FirstTurn wa(thrown.weapon, {});
        REQUIRE(wa.play({wh::bot::select(thrown.weapon), wh::bot::aim(AIM_UP)}));
        static_cast<void>(wa.play(shot()));
        CHECK(wa.stock() == STOCK - 1);
    }
}

TEST_CASE("a turn has three goes of the Blow Torch for one of the stock", "[game][bt weapons]") {
    FirstTurn turn(Weapon::BLOW_TORCH, {3, 2, 3, 6, 20});
    REQUIRE(turn.play({wh::bot::select(Weapon::BLOW_TORCH)}));
    // On this map a go soon burns out of the ground.
    constexpr std::int32_t GO_FRAMES = 40;
    for (std::int32_t go = 1; go <= 3; ++go) {
        CAPTURE(go);
        CHECK(turn.stock() == STOCK);
        REQUIRE(turn.play({wh::bot::tap(Key::SPACE), wh::bot::wait(GO_FRAMES)}));
        REQUIRE(turn.settle());
    }

    // The last one put the torch away: the key lights it no more.
    CHECK(turn.stock() == STOCK - 1);
    CHECK_FALSE(turn.play({wh::bot::tap(Key::SPACE), wh::bot::wait_for(WormState::BLOW_TORCH, GO_FRAMES)}));
}
