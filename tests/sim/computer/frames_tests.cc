// SPDX-License-Identifier: GPL-3.0-or-later
// The computer's thinking, kept between frames as plain values: each of
// them compares member by member, so a copied match with a thinking
// computer compares as WA.exe's would.
#include <wh/sim/state/computer.hh>
#include <wh/sim/state/computer_thinking.hh>

#include <catch2/catch_test_macros.hpp>

#include <type_traits>
#include <utility>

using namespace wh::sim;

namespace {

// Changes a value: a number goes up one, a list grows, an array's first
// element changes.
template <typename T>
void bump(T& value) {
    if constexpr (std::is_enum_v<T>) {
        value = static_cast<T>(std::to_underlying(value) + 1);
    } else if constexpr (std::is_integral_v<T>) {
        value = static_cast<T>(value + 1);
    } else if constexpr (std::is_same_v<T, ObjectId>) {
        ++value.value;
    } else if constexpr (std::is_same_v<T, ThinkStack>) {
        bump(value.frames);
    } else if constexpr (std::is_same_v<T, PathSearch>) {
        bump(value.depth);
    } else if constexpr (std::is_same_v<T, CollisionMask>) {
        bump(value.width);
    } else if constexpr (requires { value.emplace_back(); }) {
        value.emplace_back();
    } else {
        bump(value[0]);
    }
}

// A default value equals another, and differs from one with any one member
// changed.
template <typename T, typename... Member>
void each_member_counts(Member T::*... members) {
    const T base{};
    CHECK(base == T{});
    (
        [&] {
            T changed{};
            bump(changed.*members);
            CHECK_FALSE(changed == base);
        }(),
        ...);
}

}  // namespace

TEST_CASE("the computer's thinking compares member by member", "[computer]") {
    each_member_counts<ThinkLoopFrame>(&ThinkLoopFrame::at, &ThinkLoopFrame::result);
    each_member_counts<ThinkStepFrame>(&ThinkStepFrame::at);
    each_member_counts<DecideFrame>(&DecideFrame::at, &DecideFrame::x, &DecideFrame::y);
    each_member_counts<FindSpotsFrame>(&FindSpotsFrame::at, &FindSpotsFrame::x, &FindSpotsFrame::y,
                                       &FindSpotsFrame::route, &FindSpotsFrame::collides_with);
    each_member_counts<PathSearchFrame>(&PathSearchFrame::at, &PathSearchFrame::x, &PathSearchFrame::y,
                                        &PathSearchFrame::cannot_walk, &PathSearchFrame::penalty);
    each_member_counts<PathWalkFrame>(&PathWalkFrame::at, &PathWalkFrame::x, &PathWalkFrame::y,
                                      &PathWalkFrame::direction, &PathWalkFrame::penalty, &PathWalkFrame::drop,
                                      &PathWalkFrame::jump);
    each_member_counts<PathJumpFrame>(&PathJumpFrame::at, &PathJumpFrame::x, &PathJumpFrame::y, &PathJumpFrame::speed_x,
                                      &PathJumpFrame::speed_y, &PathJumpFrame::direction, &PathJumpFrame::penalty,
                                      &PathJumpFrame::gravity, &PathJumpFrame::land_x, &PathJumpFrame::land_y,
                                      &PathJumpFrame::land_penalty);
    each_member_counts<ShotSearchFrame>(&ShotSearchFrame::at, &ShotSearchFrame::random,
                                        &ShotSearchFrame::bazooka_first);
    each_member_counts<WeaponListFrame>(&WeaponListFrame::at, &WeaponListFrame::list, &WeaponListFrame::forced,
                                        &WeaponListFrame::random, &WeaponListFrame::tries);
    each_member_counts<WeaponSearchFrame>(&WeaponSearchFrame::at, &WeaponSearchFrame::weapon, &WeaponSearchFrame::into);
    each_member_counts<ThrowSearchFrame>(
        &ThrowSearchFrame::at, &ThrowSearchFrame::weapon, &ThrowSearchFrame::into, &ThrowSearchFrame::first_time,
        &ThrowSearchFrame::last_time, &ThrowSearchFrame::time_step, &ThrowSearchFrame::fused, &ThrowSearchFrame::worm,
        &ThrowSearchFrame::found, &ThrowSearchFrame::ticks, &ThrowSearchFrame::radius, &ThrowSearchFrame::damage,
        &ThrowSearchFrame::pull_x, &ThrowSearchFrame::pull_y, &ThrowSearchFrame::lift, &ThrowSearchFrame::fire,
        &ThrowSearchFrame::target, &ThrowSearchFrame::target_x, &ThrowSearchFrame::target_y, &ThrowSearchFrame::step,
        &ThrowSearchFrame::spot);
    each_member_counts<LineSearchFrame>(&LineSearchFrame::at, &LineSearchFrame::weapon, &LineSearchFrame::into,
                                        &LineSearchFrame::worm, &LineSearchFrame::found, &LineSearchFrame::radius,
                                        &LineSearchFrame::damage, &LineSearchFrame::target, &LineSearchFrame::target_x,
                                        &LineSearchFrame::target_y);
    each_member_counts<CloseSearchFrame>(&CloseSearchFrame::at, &CloseSearchFrame::weapon, &CloseSearchFrame::into,
                                         &CloseSearchFrame::worm, &CloseSearchFrame::found, &CloseSearchFrame::damage,
                                         &CloseSearchFrame::top, &CloseSearchFrame::target);
    each_member_counts<PlacedSearchFrame>(&PlacedSearchFrame::at, &PlacedSearchFrame::weapon, &PlacedSearchFrame::into,
                                          &PlacedSearchFrame::worm, &PlacedSearchFrame::saved_x,
                                          &PlacedSearchFrame::saved_y);
    each_member_counts<StrikeSearchFrame>(
        &StrikeSearchFrame::at, &StrikeSearchFrame::weapon, &StrikeSearchFrame::into, &StrikeSearchFrame::worm,
        &StrikeSearchFrame::direction, &StrikeSearchFrame::found, &StrikeSearchFrame::size, &StrikeSearchFrame::damage,
        &StrikeSearchFrame::slope, &StrikeSearchFrame::target, &StrikeSearchFrame::target_x,
        &StrikeSearchFrame::target_y, &StrikeSearchFrame::first, &StrikeSearchFrame::other);
    each_member_counts<HighPointFrame>(&HighPointFrame::at, &HighPointFrame::tries, &HighPointFrame::found,
                                       &HighPointFrame::best, &HighPointFrame::worm_x, &HighPointFrame::worm_y);
    each_member_counts<WeaponDraw>(&WeaponDraw::weapon, &WeaponDraw::weight);
    each_member_counts<PathEntry>(&PathEntry::x, &PathEntry::y, &PathEntry::move);
    each_member_counts<PathPlace>(&PathPlace::x, &PathPlace::y);
    each_member_counts<ThinkStack>(&ThinkStack::frames, &ThinkStack::returned);
    each_member_counts<PathSearch>(&PathSearch::worm, &PathSearch::route, &PathSearch::depth, &PathSearch::path,
                                   &PathSearch::visited_count, &PathSearch::visited, &PathSearch::abort,
                                   &PathSearch::climb, &PathSearch::jump_trigger, &PathSearch::unwound,
                                   &PathSearch::since_danger, &PathSearch::new_places, &PathSearch::write_at,
                                   &PathSearch::spot_count, &PathSearch::countdown, &PathSearch::deepest_drop);
    each_member_counts<ComputerCommand>(&ComputerCommand::id, &ComputerCommand::words, &ComputerCommand::size);
    each_member_counts<ComputerRun>(&ComputerRun::thinking, &ComputerRun::counted, &ComputerRun::going,
                                    &ComputerRun::stack, &ComputerRun::search, &ComputerRun::commands,
                                    &ComputerRun::picture, &ComputerRun::choices, &ComputerRun::candidate,
                                    &ComputerRun::high_x, &ComputerRun::high_y);
}
