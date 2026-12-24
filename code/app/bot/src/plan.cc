// SPDX-License-Identifier: GPL-3.0-or-later
// The steps plans are made of.
#include <wh/bot/plan.hh>

#include <wh/ids/weapon.hh>

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace wh::bot {

[[nodiscard]] bool grouped(Weapon weapon, std::int32_t group) {
    // Bait & Tackle's kinds come after WA's in the group of the weapon each
    // grew from.
    return group >= 0 && group < static_cast<std::int32_t>(GROUP_KEYS.size()) &&
           (wh::ids::weapon_index(weapon) < FIRST_UNGROUPED_KIND || wh::ids::bt_weapon(weapon));
}

[[nodiscard]] Step select(Weapon weapon) { return {.what = Do::SELECT, .weapon = weapon}; }

[[nodiscard]] Step face(std::int32_t way) { return {.what = Do::FACE, .a = way}; }

[[nodiscard]] Step aim(std::int32_t angle) { return {.what = Do::AIM, .a = angle}; }

[[nodiscard]] Step tap(Key key) { return {.what = Do::TAP, .key = key}; }

[[nodiscard]] Step hold(Key key, std::int32_t frames) { return {.what = Do::HOLD, .key = key, .a = frames}; }

[[nodiscard]] Step point(Place place) { return {.what = Do::POINT, .a = place.x, .b = place.y}; }

[[nodiscard]] Step click() { return {.what = Do::CLICK}; }

[[nodiscard]] Step wait(std::int32_t frames) { return {.what = Do::WAIT, .a = frames}; }

[[nodiscard]] Step keys(std::int32_t arrows, std::int32_t frames, Key tapped) {
    return {.what = Do::KEYS, .key = tapped, .a = frames, .b = arrows};
}

[[nodiscard]] Step wait_for(WormState state, std::int32_t frames) {
    return {.what = Do::WAIT_STATE, .a = static_cast<std::int32_t>(state), .b = frames};
}

[[nodiscard]] Step wait_for_shot(std::int32_t frames) { return {.what = Do::WAIT_SHOT, .a = frames}; }

[[nodiscard]] Step watch(std::int32_t least) { return {.what = Do::WATCH, .a = least}; }

[[nodiscard]] std::string_view way_name(std::int32_t way) { return way < 0 ? "left" : "right"; }

}  // namespace wh::bot
