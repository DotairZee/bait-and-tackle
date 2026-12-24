// SPDX-License-Identifier: GPL-3.0-or-later
// The plans the bot tries for each way an item is used.
#include <wh/bot/item_plans.hh>

#include <wh/bot/match_facts.hh>
#include <wh/bot/position.hh>
#include <wh/bot/walkers.hh>
#include <wh/ids/weapon.hh>
#include <wh/sim/state/weapon_def.hh>
#include <wh/sim/state/worm.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <iterator>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wh::bot {

namespace {

// An aimed shot charged by the fire key: the launchers and the thrown
// bombs, with a fuse for those that take one, after `before` (a homing
// weapon's target), and the fire key again `again` frames after the shot for
// those it sets off (the Super Banana Bomb).
std::vector<Plan> charged_plans(Weapon weapon, std::span<const std::int32_t> fuses, std::span<const std::int32_t> again,
                                std::int32_t aim_step, std::span<const std::int32_t> powers,
                                const std::vector<Step>& before = {}, std::string_view before_words = {}) {
    std::vector<Plan> plans;
    for (const std::int32_t way : {-1, 1}) {
        for (std::int32_t degrees = -30; degrees <= 75; degrees += aim_step) {
            for (const std::int32_t power : powers) {
                for (const std::int32_t fuse : fuses) {
                    for (const std::int32_t after : again) {
                        Plan plan{.steps = {select(weapon)}, .words = std::string(before_words)};
                        plan.steps.insert(plan.steps.end(), before.begin(), before.end());
                        plan.steps.push_back(face(way));
                        plan.steps.push_back(aim(AIM_LEVEL + (degrees * AIM_DEGREE)));
                        plan.words += std::format("{}, aim {:+}°, power {}", way_name(way), degrees, power);
                        if (fuse != 0) {
                            plan.steps.push_back(tap(DIGIT_KEYS[static_cast<std::size_t>(fuse)]));
                            plan.words += std::format(", fuse {}", fuse);
                        }

                        plan.steps.push_back(hold(Key::SPACE, power));
                        if (after > 0) {
                            plan.steps.push_back(wait(after));
                            plan.steps.push_back(tap(Key::SPACE));
                            plan.words += std::format(", fire again after {} frames", after);
                        }

                        plans.push_back(std::move(plan));
                    }
                }
            }
        }
    }

    return plans;
}

// A shot the fire key fires at once (the guns, the Flame Thrower, the
// Longbow), as many times as the weapon allows a turn.
std::vector<Plan> shot_plans(Weapon weapon, std::int32_t shots, std::int32_t aim_step) {
    std::vector<Plan> plans;
    for (const std::int32_t way : {-1, 1}) {
        for (std::int32_t degrees = -45; degrees <= 75; degrees += aim_step) {
            Plan plan{
                .steps = {select(weapon), face(way), aim(AIM_LEVEL + (degrees * AIM_DEGREE)), tap(Key::SPACE)},
                .words = std::format("{}, aim {:+}°, {} shot{}", way_name(way), degrees, shots, shots == 1 ? "" : "s")};
            for (std::int32_t shot = 1; shot < shots; ++shot) {
                plan.steps.push_back(wait_for_shot(NEXT_SHOT_FRAMES));
                plan.steps.push_back(wait(KEY_GAP));
                plan.steps.push_back(tap(Key::SPACE));
            }

            plans.push_back(std::move(plan));
        }
    }

    return plans;
}

// What setting off a walker is to be worth at least (Do::WATCH), as
// judge_turn() counts it: a good hit, or a worm killed or several hit.
constexpr std::array WATCHED_WORTH{300, 600};

// `plan` with its walker watched and set off once worth `least`.
void watched(Plan& plan, std::int32_t least) {
    plan.steps.push_back(watch(least));
    plan.words += std::format(", set off once worth {}", least);
}

// The Sheep Launcher: the fire key again `again` frames after the shot, or,
// where that is 0, the sheep watched as it runs once it has landed.
std::vector<Plan> launched_plans(std::span<const std::int32_t> again, std::int32_t aim_step,
                                 std::span<const std::int32_t> powers) {
    std::vector<Plan> plans = charged_plans(Weapon::SHEEP_LAUNCHER, std::array{3}, again, aim_step, powers);
    for (Plan& plan : plans) {
        if (plan.steps.back().what == Do::HOLD) {
            watched(plan, WATCHED_WORTH.front());
        }
    }

    return plans;
}

// A weapon set down beside the worm after a walk (Dynamite, the sheep, the
// Mole Bomb, the walkers), and a walk back: set off with the fire key after a
// while, or once a walker is where that does the most, or left to go.
std::vector<Plan> placed_plans(Weapon weapon) {
    struct SetOff {
        std::int32_t after = 0;  // frames until the fire key; 0 is left to go
        std::int32_t worth = 0;  // or, not 0, watched until that is worth this much
    };

    const std::vector<SetOff> goes = set_off_running(weapon)
                                         ? std::vector<SetOff>{{.after = 40},
                                                               {.after = 90},
                                                               {.worth = WATCHED_WORTH[0]},
                                                               {.worth = WATCHED_WORTH[1]}}
                                         : std::vector<SetOff>{{}, {.after = 40}, {.after = 90}, {.after = 150}};
    std::vector<Plan> plans;
    for (const std::int32_t way : {-1, 1}) {
        for (const std::int32_t walk : {0, 25, 60}) {
            for (const auto [after, worth] : goes) {
                for (const std::int32_t back : {50, 120}) {
                    Plan plan{.steps = {select(weapon), face(way)},
                              .words = std::format("walk {} {} frames, drop", way_name(way), walk)};
                    if (walk > 0) {
                        plan.steps.push_back(hold(way < 0 ? Key::LEFT : Key::RIGHT, walk));
                    }

                    plan.steps.push_back(wait(10));
                    plan.steps.push_back(tap(Key::SPACE));
                    if (worth > 0) {
                        watched(plan, worth);
                    } else if (after > 0) {
                        plan.steps.push_back(wait(after));
                        plan.steps.push_back(tap(Key::SPACE));
                        plan.words += std::format(", set off after {}", after);
                    }

                    plan.steps.push_back(wait(4));
                    plan.steps.push_back(hold(way < 0 ? Key::RIGHT : Key::LEFT, back));
                    plan.words += std::format(", walk back {}", back);
                    plans.push_back(std::move(plan));
                }
            }
        }
    }

    return plans;
}

// The Super Sheep and the Aqua Sheep: let go, taken to the air with the fire
// key, steered a while with an arrow, and set off with the fire key.
std::vector<Plan> flier_plans(Weapon weapon) {
    std::vector<Plan> plans;
    for (const std::int32_t way : {-1, 1}) {
        for (const std::int32_t lift : {15, 40}) {
            for (const Key steer : {Key::LEFT, Key::RIGHT}) {
                for (const std::int32_t turn : {0, 8, 16, 30}) {
                    for (const std::int32_t fly : {30, 60, 100}) {
                        if (turn == 0 && steer == Key::RIGHT) {
                            continue;
                        }

                        Plan plan{.steps = {select(weapon), face(way), tap(Key::SPACE), wait(lift), tap(Key::SPACE)},
                                  .words = std::format("{}, let go, up after {}, steer {} {} frames, set off after {}",
                                                       way_name(way), lift, steer == Key::LEFT ? "left" : "right", turn,
                                                       fly)};
                        if (turn > 0) {
                            plan.steps.push_back(hold(steer, turn));
                        }

                        plan.steps.push_back(wait(fly));
                        plan.steps.push_back(tap(Key::SPACE));
                        plans.push_back(std::move(plan));
                    }
                }
            }
        }
    }

    return plans;
}

// A weapon used where the worm stands (close combat, the tools, the
// utilities): a walk toward a way, an aim for those that aim, and the fire
// key.
std::vector<Plan> in_place_plans(Weapon weapon) {
    std::vector<Plan> plans;
    for (const std::int32_t way : {-1, 1}) {
        for (const std::int32_t walk : {0, 30, 80}) {
            for (const std::int32_t degrees : {-30, 0, 30, 60}) {
                Plan plan{.steps = {select(weapon), face(way)},
                          .words = std::format("{}, walk {}, aim {:+}°, fire", way_name(way), walk, degrees)};
                if (walk > 0) {
                    plan.steps.push_back(hold(way < 0 ? Key::LEFT : Key::RIGHT, walk));
                }

                plan.steps.push_back(aim(AIM_LEVEL + (degrees * AIM_DEGREE)));
                plan.steps.push_back(tap(Key::SPACE));
                plan.steps.push_back(wait(5));
                // The Double Prod's second push follows once the first's
                // stick is back.
                if (weapon == Weapon::DOUBLE_PROD) {
                    plan.steps.push_back(wait_for_shot(NEXT_SHOT_FRAMES));
                    plan.steps.push_back(wait(KEY_GAP));
                    plan.steps.push_back(tap(Key::SPACE));
                    plan.steps.push_back(wait(5));
                }

                plans.push_back(std::move(plan));
            }
        }
    }

    return plans;
}

// The Jet Pack: lit with the fire key, flown up and to a side, and let go
// with the fire key.
std::vector<Plan> jet_pack_plans() {
    std::vector<Plan> plans;
    for (const std::int32_t way : {-1, 1}) {
        for (const std::int32_t up : {10, 25, 50}) {
            for (const std::int32_t side : {0, 20, 50}) {
                Plan plan{.steps = {select(Weapon::JET_PACK), face(way), tap(Key::SPACE), wait(4)},
                          .words = std::format("light, up {}, {} {}, let go", up, way_name(way), side)};
                plan.steps.push_back(hold(Key::UP, up));
                if (side > 0) {
                    plan.steps.push_back(hold(way < 0 ? Key::LEFT : Key::RIGHT, side));
                }

                plan.steps.push_back(tap(Key::SPACE));
                plans.push_back(std::move(plan));
            }
        }
    }

    return plans;
}

// The Bungee: held while the worm walks off a ledge, and let go with the fire
// key.
std::vector<Plan> bungee_plans() {
    std::vector<Plan> plans;
    for (const std::int32_t way : {-1, 1}) {
        for (const std::int32_t walk : {20, 50, 90, 140, 200, 300, 420, 560}) {
            for (const std::int32_t hang : {40, 100}) {
                plans.push_back({.steps = {select(Weapon::BUNGEE), face(way),
                                           hold(way < 0 ? Key::LEFT : Key::RIGHT, walk), wait(hang), tap(Key::SPACE)},
                                 .words = std::format("walk {} {}, hang {}, let go", way_name(way), walk, hang)});
            }
        }
    }

    return plans;
}

// The Parachute: opened with the fire key in the air, after a jump, a
// backflip or a walk off a ledge.
std::vector<Plan> parachute_plans() {
    std::vector<Plan> plans;
    for (const std::int32_t way : {-1, 1}) {
        for (const Key jump : {Key::RETURN, Key::BACKSPACE}) {
            for (const std::int32_t after : {6, 12, 20}) {
                plans.push_back(
                    {.steps = {select(Weapon::PARACHUTE), face(way), tap(jump), wait(after), tap(Key::SPACE)},
                     .words = std::format("{}, {}, open after {}", way_name(way),
                                          jump == Key::RETURN ? "jump" : "backflip", after)});
            }
        }

        for (const std::int32_t walk : {30, 80, 150}) {
            plans.push_back({.steps = {select(Weapon::PARACHUTE), face(way),
                                       hold(way < 0 ? Key::LEFT : Key::RIGHT, walk), tap(Key::SPACE)},
                             .words = std::format("walk {} {}, open", way_name(way), walk)});
        }
    }

    return plans;
}

// The mine is dropped at the worm's feet, after a walk; in the retreat the
// worm walks back the other way, or it stands beside the mine as it arms.
std::vector<Plan> mine_plans() {
    std::vector<Plan> plans;
    for (const std::int32_t way : {-1, 1}) {
        for (const std::int32_t walk : {0, 15, 30, 60, 100, 150}) {
            for (const std::int32_t back : {40, 80, 140}) {
                Plan plan{.steps = {select(Weapon::MINE), face(way)},
                          .words = std::format("walk {} {} frames, drop, walk back {}", way_name(way), walk, back)};
                if (walk > 0) {
                    plan.steps.push_back(hold(way < 0 ? Key::LEFT : Key::RIGHT, walk));
                }

                plan.steps.push_back(wait(10));
                plan.steps.push_back(tap(Key::SPACE));
                plan.steps.push_back(wait(4));
                plan.steps.push_back(hold(way < 0 ? Key::RIGHT : Key::LEFT, back));
                plans.push_back(std::move(plan));
            }
        }
    }

    return plans;
}

// The blowtorch burns a tunnel along its aim.
std::vector<Plan> blowtorch_plans(Weapon weapon) {
    std::vector<Plan> plans;
    for (const std::int32_t way : {-1, 1}) {
        for (const std::int32_t degrees : {-45, 0, 45}) {
            plans.push_back(
                {.steps = {select(weapon), face(way), aim(AIM_LEVEL + (degrees * AIM_DEGREE)), tap(Key::SPACE)},
                 .words = std::format("{}, aim {:+}°", way_name(way), degrees)});
        }
    }

    return plans;
}

// The places around the nearest enemy worms a cursor weapon may aim at.
std::vector<Place> around_enemies(const wh::sim::MatchState& state, std::uint32_t team, Place from) {
    std::vector<Place> places = enemies(state, team);
    std::ranges::sort(places, [from](Place one, Place other) { return distance(one, from) < distance(other, from); });
    if (places.size() > 2) {
        places.resize(2);
    }

    std::vector<Place> targets;
    for (const Place enemy : places) {
        for (const std::int32_t dx : {-90, -60, -40, 40, 60, 90}) {
            for (const std::int32_t dy : {-40, -15}) {
                targets.push_back({.x = enemy.x + dx, .y = enemy.y + dy});
            }
        }
    }

    return targets;
}

std::vector<Plan> teleport_plans(const wh::sim::MatchState& state, Turn turn, Place from, Weapon weapon) {
    std::vector<Plan> plans;
    for (const Place target : around_enemies(state, turn.team, from)) {
        // The click sets the target and uses the item.
        plans.push_back({.steps = {select(weapon), wait(4), point(target), wait(2), click(), wait(10)},
                         .words = std::format("to {} {}", target.x, target.y)});
    }

    return plans;
}

// A girder between the worm and the nearest enemy worm.
std::vector<Plan> girder_plans(const wh::sim::MatchState& state, Turn turn, Place from, Weapon weapon) {
    Place toward = from;
    std::int32_t best = std::numeric_limits<std::int32_t>::max();
    for (const Place other : enemies(state, turn.team)) {
        if (distance(other, from) < best) {
            best = distance(other, from);
            toward = other;
        }
    }

    const std::int32_t way = toward.x < from.x ? -1 : 1;
    std::vector<Plan> plans;
    for (const std::int32_t shapes : {0, 2, 4}) {
        for (const std::int32_t dx : {40, 60, 90}) {
            for (const std::int32_t dy : {-30, -10}) {
                const Place target{.x = from.x + (way * dx), .y = from.y + dy};
                Plan plan{.steps = {select(weapon), wait(4)},
                          .words = std::format("shape +{}, at {} {}", shapes, target.x, target.y)};
                for (std::int32_t index = 0; index < shapes; ++index) {
                    plan.steps.push_back(tap(Key::RIGHT));
                }

                plan.steps.push_back(point(target));
                plan.steps.push_back(wait(2));
                plan.steps.push_back(click());
                plan.steps.push_back(wait(10));
                plans.push_back(std::move(plan));
            }
        }
    }

    return plans;
}

// The two enemy worms nearest `from`, nearest first.
std::vector<Place> nearest_enemies(const wh::sim::MatchState& state, std::uint32_t team, Place from) {
    std::vector<Place> places = enemies(state, team);
    std::ranges::sort(places, [from](Place one, Place other) { return distance(one, from) < distance(other, from); });
    if (places.size() > 2) {
        places.resize(2);
    }

    return places;
}

// Whether the weapon needs its cursor on an enemy worm: a click beside one
// does nothing.
bool picks_a_worm(Weapon weapon) { return weapon == Weapon::MARKED_FOR_DEATH || weapon == Weapon::STEAL; }

// A weapon aimed at a point picked with the cursor (the strikes, the MB
// Bomb, the Concrete Donkey): a way with an arrow, for those that come from
// a side, then a click on or beside an enemy worm; on it alone, from one side,
// for one that picks a worm.
std::vector<Plan> targeted_plans(const wh::sim::MatchState& state, Turn turn, Place from, Weapon weapon) {
    constexpr std::array WAYS{Key::LEFT, Key::RIGHT};
    constexpr std::array BESIDE{-40, -15, 0, 15, 40};
    constexpr std::array ON_IT{0};
    const bool on_it = picks_a_worm(weapon);
    std::vector<Plan> plans;
    for (const Key way : std::span(WAYS).first(on_it ? 1 : WAYS.size())) {
        for (const Place enemy : nearest_enemies(state, turn.team, from)) {
            for (const std::int32_t dx : on_it ? std::span<const std::int32_t>(ON_IT) : std::span(BESIDE)) {
                const Place target{.x = enemy.x + dx, .y = enemy.y};
                plans.push_back(
                    {.steps = {select(weapon), wait(4), tap(way), wait(4), point(target), wait(2), click(), wait(10)},
                     .words = std::format("from the {}, at {} {}", way == Key::LEFT ? "left" : "right", target.x,
                                          target.y)});
            }
        }
    }

    return plans;
}

// A homing weapon (the Homing Missile, the Homing Pigeon, the Magic Bullet):
// its target clicked on an enemy worm, then aimed and fired.
std::vector<Plan> homing_plans(const wh::sim::MatchState& state, Turn turn, Place from, Weapon weapon) {
    std::vector<Plan> plans;
    for (const Place enemy : nearest_enemies(state, turn.team, from)) {
        const std::vector<Step> target{wait(4), point(enemy), wait(2), click(), wait(4)};
        std::vector<Plan> aimed = charged_plans(weapon, std::array{0}, std::array{0}, 15, std::array{12, 24, 36, 44},
                                                target, std::format("target {} {}, ", enemy.x, enemy.y));
        std::ranges::move(aimed, std::back_inserter(plans));
    }

    return plans;
}

// The Teleport onto a crate, one holding `weapon` or the nearest, or just
// above it, once it has had a while to land: the hands point at it where it
// is then.
std::vector<Plan> crate_plans(const wh::sim::MatchState& state, Weapon weapon) {
    std::vector<Plan> plans;
    for (const Weapon holding : {weapon, Weapon::NONE}) {
        if (crates(state, holding).empty()) {
            continue;
        }

        for (const std::int32_t settle : {0, 120, 250}) {
            for (const std::int32_t dx : {0, -10, 10}) {
                for (const std::int32_t dy : {0, -12, -25}) {
                    plans.push_back({.steps = {wait(settle),
                                               select(Weapon::TELEPORT),
                                               wait(4),
                                               {.what = Do::POINT_CRATE, .a = dx, .b = dy, .weapon = holding},
                                               wait(2),
                                               click(),
                                               wait(10)},
                                     .words = std::format("after {}, teleport {} {} from the {} crate", settle, dx, dy,
                                                          holding == Weapon::NONE ? "nearest" : "item's")});
                }
            }
        }
    }

    return plans;
}

}  // namespace

std::vector<Step> rope_throw(RopeAim at) {
    return {select(Weapon::NINJA_ROPE), face(at.way), aim(AIM_LEVEL + (at.degrees * AIM_DEGREE)), tap(Key::SPACE),
            wait_for(WormState::NINJA_ROPE, 60)};
}

std::vector<RopeAim> rope_aims() {
    std::vector<RopeAim> aims;
    for (const std::int32_t way : {-1, 1}) {
        for (std::int32_t degrees = -60; degrees <= 88; degrees += 8) {
            aims.push_back({.way = way, .degrees = degrees});
        }
    }

    return aims;
}

// From an aim the rope catches at: a swing either way, the rope wound in or
// let out as it swings, then let go with the jump key.
namespace {

std::vector<Plan> rope_plans(std::span<const RopeAim> aims) {
    std::vector<Plan> plans;
    for (const RopeAim at : aims) {
        for (const std::int32_t swing_way : {-1, 1}) {
            for (const std::int32_t swing : {0, 30, 60, 100}) {
                for (const Key wind : {Key::NONE, Key::UP, Key::DOWN}) {
                    if ((swing == 0 && swing_way > 0) || (swing == 0 && wind != Key::NONE)) {
                        continue;
                    }

                    Plan plan{.steps = rope_throw(at),
                              .words = std::format("{}, aim {:+}°, swing {} {} frames{}, let go", way_name(at.way),
                                                   at.degrees, way_name(swing_way), swing,
                                                   wind == Key::UP     ? " winding in"
                                                   : wind == Key::DOWN ? " letting out"
                                                                       : "")};
                    if (swing > 0) {
                        if (wind != Key::NONE) {
                            plan.steps.push_back({.what = Do::HOLD_TWO,
                                                  .key = swing_way < 0 ? Key::LEFT : Key::RIGHT,
                                                  .a = swing,
                                                  .other = wind});
                        } else {
                            plan.steps.push_back(hold(swing_way < 0 ? Key::LEFT : Key::RIGHT, swing));
                        }
                    }

                    plan.steps.push_back(tap(Key::RETURN));
                    plans.push_back(std::move(plan));
                }
            }
        }
    }

    return plans;
}

}  // namespace

[[nodiscard]] Use use_of(const wh::sim::MatchState& state, Weapon weapon) {
    // A crafted kind is used as the weapon it is made after.
    switch (wh::ids::crafted_from(weapon)) {
    case Weapon::MINE:
        return Use::MINE;
    case Weapon::BLOW_TORCH:
        return Use::BLOWTORCH;
    case Weapon::TELEPORT:
        return Use::TELEPORT;
    case Weapon::GIRDER:
    case Weapon::BRIDGEKIT:
        return Use::GIRDER;
    case Weapon::NINJA_ROPE:
        return Use::ROPE;
    case Weapon::JET_PACK:
        return Use::JET_PACK;
    case Weapon::BUNGEE:
        return Use::BUNGEE;
    case Weapon::PARACHUTE:
        return Use::PARACHUTE;
    case Weapon::SUPER_SHEEP:
    case Weapon::AQUA_SHEEP:
        return Use::FLIER;
    case Weapon::HOMING_MISSILE:
    case Weapon::HOMING_PIGEON:
    case Weapon::MAGIC_BULLET:
    // Its worm marks a target that the bomblets turn toward.
    case Weapon::HOMING_CLUSTER_BOMB:
        return Use::HOMING;
    case Weapon::DAMAGEX2:
        return Use::DOUBLED;
    case Weapon::CRATESPY:
    case Weapon::DOUBLE_TIME:
    case Weapon::CRATE_SHOWER:
        return Use::FROM_CRATE;
    default:
        break;
    }

    const wh::sim::WeaponDef& def = wh::sim::weapon_def(state.setup, weapon);
    switch (def.aim_style) {
    case wh::sim::AimStyle::AIMED:
        return wh::sim::firing_mode(def) == wh::sim::FiringMode::CHARGED ? Use::CHARGED : Use::SHOT;
    case wh::sim::AimStyle::PLACED:
        return Use::PLACED;
    case wh::sim::AimStyle::TARGETED:
        return Use::TARGETED;
    case wh::sim::AimStyle::NONE:
    case wh::sim::AimStyle::IN_PLACE:
        break;
    }

    return Use::IN_PLACE;
}

std::vector<Plan> plans_for(Weapon weapon, Use use, const wh::sim::MatchState& state, Turn turn,
                            std::span<const RopeAim> rope_catches) {
    const wh::sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    const Place from =
        worm != nullptr ? Place{.x = worm->entity.block.x.whole(), .y = worm->entity.block.y.whole()} : Place{};
    const wh::sim::WeaponDef& def = wh::sim::weapon_def(state.setup, weapon);
    const bool thrown = wh::sim::aimed_type(def) == wh::sim::AimedType::THROWN;
    constexpr std::array ALL_POWERS{6, 12, 18, 24, 30, 36, 44};
    switch (use) {
    case Use::CHARGED:
        if (weapon == Weapon::SHEEP_LAUNCHER) {
            return launched_plans(std::array{0, 30, 60}, 15, ALL_POWERS);
        }

        // The fire key sets it off once it is out.
        if (weapon == Weapon::SUPER_BANANA) {
            return charged_plans(weapon, std::array{3}, std::array{0, 30, 60}, 15, ALL_POWERS);
        }

        return thrown ? charged_plans(weapon, std::array{1, 3, 5}, std::array{0}, 7, ALL_POWERS)
                      : charged_plans(weapon, std::array{0}, std::array{0}, 7, ALL_POWERS);
    case Use::HOMING:
        return homing_plans(state, turn, from, weapon);
    case Use::SHOT:
        return shot_plans(weapon, std::max(def.shot_limit, 1), 5);
    case Use::PLACED:
        return placed_plans(weapon);
    case Use::FLIER:
        return flier_plans(weapon);
    case Use::TARGETED:
        return targeted_plans(state, turn, from, weapon);
    case Use::IN_PLACE:
        return in_place_plans(weapon);
    case Use::MINE:
        return mine_plans();
    case Use::BLOWTORCH:
        return blowtorch_plans(weapon);
    case Use::TELEPORT:
        return teleport_plans(state, turn, from, weapon);
    case Use::GIRDER:
        return girder_plans(state, turn, from, weapon);
    case Use::ROPE:
        return rope_plans(rope_catches);
    case Use::JET_PACK:
        return jet_pack_plans();
    case Use::BUNGEE:
        return bungee_plans();
    case Use::PARACHUTE:
        return parachute_plans();
    case Use::FROM_CRATE:
        return crate_plans(state, weapon);
    case Use::DOUBLED: {
        // The Damage x2 acts as it is picked; a Bazooka shot the same turn
        // shows it, its damage doubled.
        std::vector<Plan> plans = charged_plans(Weapon::BAZOOKA, std::array{0}, std::array{0}, 7, ALL_POWERS);
        for (Plan& plan : plans) {
            plan.steps.insert(plan.steps.begin(), {select(Weapon::DAMAGEX2), wait(10)});
            plan.words = "Damage x2, then a Bazooka " + plan.words;
        }

        return plans;
    }
    }

    return {};
}

std::vector<Plan> coarse_plans(Weapon weapon, Use use, const sim::MatchState& state, Turn turn) {
    const sim::WeaponDef& def = sim::weapon_def(state.setup, weapon);
    constexpr std::int32_t COARSE_AIM = 15;
    constexpr std::array COARSE_POWERS{12, 24, 36, 44};
    switch (use) {
    case Use::CHARGED:
        if (weapon == Weapon::SHEEP_LAUNCHER) {
            return launched_plans(std::array{0, 40}, COARSE_AIM, COARSE_POWERS);
        }

        if (weapon == Weapon::SUPER_BANANA) {
            return charged_plans(weapon, std::array{3}, std::array{0, 40}, COARSE_AIM, COARSE_POWERS);
        }

        return sim::aimed_type(def) == sim::AimedType::THROWN
                   ? charged_plans(weapon, std::array{3}, std::array{0}, COARSE_AIM, COARSE_POWERS)
                   : charged_plans(weapon, std::array{0}, std::array{0}, COARSE_AIM, COARSE_POWERS);
    case Use::SHOT:
        return shot_plans(weapon, std::max(def.shot_limit, 1), COARSE_AIM);
    case Use::HOMING:
    case Use::PLACED:
    case Use::FLIER:
    case Use::TARGETED:
    case Use::IN_PLACE:
    case Use::MINE:
    case Use::BLOWTORCH:
    case Use::TELEPORT:
    case Use::GIRDER:
    case Use::ROPE:
    case Use::JET_PACK:
    case Use::BUNGEE:
    case Use::PARACHUTE:
    case Use::FROM_CRATE:
    case Use::DOUBLED:
        break;
    }

    return plans_for(weapon, use, state, turn, {});
}

Plan varied(Plan plan, std::uint32_t draw) {
    // The most each is off, either way.
    constexpr std::int32_t AIM_OFF = 7;    // degrees
    constexpr std::int32_t POWER_OFF = 4;  // frames of the fire key
    constexpr std::int32_t WALK_OFF = 25;  // hundredths of the walk
    constexpr std::int32_t HUNDREDTHS = 100;
    // Each its own digits of the draw.
    std::uint32_t digits = draw;
    const auto off = [&digits](std::int32_t most) {
        const std::uint32_t span = static_cast<std::uint32_t>(2 * most) + 1;
        const std::int32_t drawn = static_cast<std::int32_t>(digits % span) - most;
        digits /= span;
        return drawn;
    };
    const std::int32_t aim_off = off(AIM_OFF);
    const std::int32_t power_off = off(POWER_OFF);
    const std::int32_t walk_off = off(WALK_OFF);
    for (Step& step : plan.steps) {
        if (step.what == Do::AIM) {
            step.a += aim_off * AIM_DEGREE;
        } else if (step.what == Do::HOLD && step.key == Key::SPACE) {
            step.a = std::max(step.a + power_off, 1);
        } else if (step.what == Do::HOLD && (step.key == Key::LEFT || step.key == Key::RIGHT)) {
            step.a = std::max(step.a * (HUNDREDTHS + walk_off) / HUNDREDTHS, 1);
        }
    }

    plan.words += ", varied";
    return plan;
}

Plan skip_after(const sim::MatchState& state, Turn turn, Plan&& plan) {
    if (can_choose(state, turn.team, Weapon::SKIP_GO)) {
        plan.steps.insert(plan.steps.end(), {wait(KEY_GAP * 3), select(Weapon::SKIP_GO), wait(KEY_GAP * 2),
                                             tap(Key::SPACE), wait(KEY_GAP * 2)});
        plan.words += ", then skip";
    }

    return std::move(plan);
}

std::vector<Place> travel_spots(const sim::MatchState& state, std::uint32_t team, bool for_a_shot) {
    // Each column read, this far apart; the air a worm needs above the land
    // it stands on; how far above the land the worm is put.
    constexpr std::int32_t COLUMN_STEP = 20;
    constexpr std::int32_t HEADROOM = 24;
    constexpr std::int32_t ABOVE_LAND = 10;
    const std::vector<Place> others = enemies(state, team);
    if (others.empty()) {
        return {};
    }

    struct Spot {
        Place place;
        std::int32_t off;  // from SPOT_IDEAL
    };

    const sim::CollisionMask& mask = state.landscape.mask;
    const std::int32_t lowest = std::min(mask.height, state.data.frame.water_level - WATER_MARGIN);
    // With an enemy worm in clear sight, and with none; or all as one.
    std::array<std::vector<Spot>, 2> found;
    for (std::int32_t x = COLUMN_STEP / 2; x < mask.width; x += COLUMN_STEP) {
        std::int32_t air = 0;
        for (std::int32_t y = 0; y < lowest; ++y) {
            if (!land_at(state, {.x = x, .y = y})) {
                ++air;
                continue;
            }

            if (air >= HEADROOM) {
                const Place stand{.x = x, .y = y - ABOVE_LAND};
                const std::int32_t away = nearest(stand, others);
                if (away >= SPOT_NEAREST && away <= SPOT_FARTHEST) {
                    const bool blind =
                        for_a_shot && std::ranges::none_of(others, [&state, stand](Place enemy) {
                            return distance(stand, enemy) < EXPOSED_RANGE && clear_between(state, stand, enemy);
                        });
                    found.at(blind ? 1 : 0).push_back({.place = stand, .off = std::abs(away - SPOT_IDEAL)});
                }
            }

            air = 0;
        }
    }

    for (std::vector<Spot>& kind : found) {
        std::ranges::stable_sort(kind, {}, &Spot::off);
    }

    // The next of each kind in turn, as long as there is one.
    std::vector<Place> spots;
    std::array<std::size_t, 2> next{};
    for (std::size_t kind = 0; spots.size() < MOST_SPOTS; kind = 1 - kind) {
        const auto apart = [&spots](const Spot& spot) {
            return std::ranges::none_of(spots,
                                        [&spot](Place taken) { return distance(taken, spot.place) < SPOT_SPACING; });
        };
        for (const std::size_t from : {kind, 1 - kind}) {
            const std::vector<Spot>& all = found.at(from);
            const auto one = std::find_if(all.begin() + static_cast<std::ptrdiff_t>(next.at(from)), all.end(), apart);
            next.at(from) = static_cast<std::size_t>(one - all.begin());
            if (one != all.end()) {
                spots.push_back(one->place);
                break;
            }
        }

        if (next.at(0) == found.at(0).size() && next.at(1) == found.at(1).size()) {
            break;
        }
    }

    return spots;
}

std::vector<Plan> teleport_travel_plans(const sim::MatchState& state, Turn turn, bool for_a_shot, Weapon weapon) {
    std::vector<Plan> plans;
    for (const Place spot : travel_spots(state, turn.team, for_a_shot)) {
        plans.push_back({.steps = {select(weapon), wait(4), point(spot), wait(2), click(), wait(10)},
                         .words = std::format("teleport to {} {}", spot.x, spot.y)});
    }

    return plans;
}

std::vector<Plan> crate_plans(const sim::MatchState& state, Turn turn) {
    const sim::Worm* const worm = worm_of(state, turn.team, turn.worm);
    if (worm == nullptr) {
        return {};
    }

    const Place at = place_of(*worm);
    std::vector<Place> near;
    for (const Place crate : crates(state)) {
        if (distance(at, crate) <= CRATE_REACH) {
            near.push_back(crate);
        }
    }

    std::ranges::sort(near, {}, [at](Place crate) { return distance(at, crate); });
    if (near.size() > MOST_CRATES) {
        near.resize(MOST_CRATES);
    }

    const bool teleports = can_choose(state, turn.team, Weapon::TELEPORT);
    std::vector<Plan> plans;
    for (const Place crate : near) {
        if (teleports) {
            plans.push_back({.steps = {select(Weapon::TELEPORT), wait(4), point(crate), wait(2), click(), wait(10)},
                             .words = std::format("teleport onto the crate at {} {}", crate.x, crate.y)});
        }

        const std::int32_t way = crate.x < at.x ? -1 : 1;
        const Key arrow = way < 0 ? Key::LEFT : Key::RIGHT;
        for (const std::int32_t frames : MOVE_WALKS) {
            plans.push_back(skip_after(state, turn,
                                       {.steps = {hold(arrow, frames)},
                                        .words = std::format("walk {} {} to the crate", way_name(way), frames)}));
            plans.push_back(skip_after(
                state, turn,
                {.steps = {hold(arrow, frames), tap(Key::RETURN), wait(JUMP_LANDING), hold(arrow, MOVE_WALKS[1])},
                 .words = std::format("walk {} {}, jump, walk on to the crate", way_name(way), frames)}));
        }
    }

    return plans;
}

std::vector<Plan> move_plans(const sim::MatchState& state, Turn turn) {
    const auto ended = [&state, turn](Plan&& plan) { return skip_after(state, turn, std::move(plan)); };

    std::vector<Plan> plans;
    for (const std::int32_t way : {-1, 1}) {
        const Key arrow = way < 0 ? Key::LEFT : Key::RIGHT;
        for (const std::int32_t frames : MOVE_WALKS) {
            plans.push_back(
                ended({.steps = {hold(arrow, frames)}, .words = std::format("walk {} {}", way_name(way), frames)}));
        }

        for (const Key jump : {Key::RETURN, Key::BACKSPACE}) {
            for (const std::int32_t frames : {0, MOVE_WALKS[1]}) {
                Plan leap{.steps = {face(way)},
                          .words = std::format("{}, walk {}, {}", way_name(way), frames,
                                               jump == Key::RETURN ? "jump" : "backflip")};
                if (frames > 0) {
                    leap.steps.push_back(hold(arrow, frames));
                }

                leap.steps.push_back(tap(jump));
                leap.steps.push_back(wait(JUMP_LANDING));
                plans.push_back(ended(std::move(leap)));
            }
        }

        // Up a step or over a gap on the way: a walk, a jump, and on.
        for (const std::int32_t before : {MOVE_WALKS[1], MOVE_WALKS[3]}) {
            plans.push_back(
                ended({.steps = {hold(arrow, before), tap(Key::RETURN), wait(JUMP_LANDING), hold(arrow, MOVE_WALKS[2])},
                       .words = std::format("walk {} {}, jump, walk on {}", way_name(way), before, MOVE_WALKS[2])}));
        }
    }

    return plans;
}

}  // namespace wh::bot
