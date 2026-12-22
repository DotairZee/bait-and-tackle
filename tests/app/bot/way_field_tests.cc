// SPDX-License-Identifier: GPL-3.0-or-later
// The ways round the land on the test match's map: as long as the straight
// line in the open, longer behind a wall, and none to nowhere.
#include <bot_match.hh>

#include <wh/bot/match_facts.hh>
#include <wh/bot/plan.hh>
#include <wh/bot/way_field.hh>
#include <wh/sim/state/landscape.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <span>

using namespace wh::bot;

namespace {

// The field's squares are 8 pixels, so a way is told to within a few.
constexpr std::int32_t ROUGHLY = 32;
constexpr std::int32_t APART = 200;
constexpr std::int32_t WALL_HALF_HEIGHT = 120;
constexpr std::int32_t WALL_HALF_WIDTH = 8;

// The test match with an empty map, or one wall in the middle of it.
std::unique_ptr<wh::sim::MatchState> emptied(const testing::BotMatch& match) {
    auto state = std::make_unique<wh::sim::MatchState>(match.live->state());
    std::ranges::fill(state->landscape.mask.rows, std::uint8_t{0});
    return state;
}

}  // namespace

TEST_CASE("in the open a way is as long as the straight line, and nothing where it ends", "[way]") {
    const testing::BotMatch match;
    const auto state = emptied(match);
    const Place middle{.x = state->landscape.mask.width / 2, .y = state->landscape.mask.height / 2};
    const WayField field(*state, std::array{middle});
    CHECK(field.from(middle) == 0);
    CHECK(std::abs(field.from({.x = middle.x + APART, .y = middle.y}) - APART) <= ROUGHLY);
    CHECK(std::abs(field.from({.x = middle.x, .y = middle.y - APART}) - APART) <= ROUGHLY);
}

TEST_CASE("behind a wall a way goes round it", "[way]") {
    const testing::BotMatch match;
    const auto state = emptied(match);
    wh::sim::CollisionMask& mask = state->landscape.mask;
    const Place middle{.x = mask.width / 2, .y = mask.height / 2};
    constexpr std::int32_t BITS_A_BYTE = 8;
    for (std::int32_t y = middle.y - WALL_HALF_HEIGHT; y <= middle.y + WALL_HALF_HEIGHT; ++y) {
        for (std::int32_t x = middle.x - WALL_HALF_WIDTH; x <= middle.x + WALL_HALF_WIDTH; ++x) {
            std::uint8_t& byte =
                mask.rows.at((static_cast<std::size_t>(y) * mask.stride) + static_cast<std::size_t>(x / BITS_A_BYTE));
            byte = static_cast<std::uint8_t>(byte | (1U << (x % BITS_A_BYTE)));
        }
    }

    const Place left{.x = middle.x - (APART / 2), .y = middle.y};
    const Place right{.x = middle.x + (APART / 2), .y = middle.y};
    const WayField field(*state, std::array{left});
    CHECK(field.from(right) > APART + (WALL_HALF_HEIGHT / 2));
    CHECK(field.from(right) < NO_WAY);
    // From in the wall the way is from the air beside it.
    CHECK(std::abs(WayField(*state, std::array{right}).from(middle) - (APART / 2)) <= ROUGHLY);
}

TEST_CASE("there is no way to nowhere, or from far under the water", "[way]") {
    const testing::BotMatch match;
    const auto state = emptied(match);
    const Place middle{.x = state->landscape.mask.width / 2, .y = state->landscape.mask.height / 2};
    CHECK(WayField(*state, std::span<const Place>{}).from(middle) == NO_WAY);
    const WayField field(*state, std::array{middle});
    CHECK(field.from({.x = middle.x, .y = state->data.frame.water_level + APART}) == NO_WAY);
    CHECK(field.from({.x = -APART, .y = middle.y}) == NO_WAY);
}
