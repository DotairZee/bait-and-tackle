// SPDX-License-Identifier: GPL-3.0-or-later
// The bot's difficulties and personalities, and the community schemes whose
// rules it knows, by name, as the tools take them.
#pragma once

#include <wh/bot/judge.hh>
#include <wh/bot/rules.hh>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>

namespace wh::tools {

inline constexpr std::array<std::pair<std::string_view, bot::Difficulty>, 4> DIFFICULTIES{{
    {"easy", bot::Difficulty::EASY},
    {"medium", bot::Difficulty::MEDIUM},
    {"hard", bot::Difficulty::HARD},
    {"expert", bot::Difficulty::EXPERT},
}};

inline constexpr std::array<std::pair<std::string_view, bot::Personality>, 5> PERSONALITIES{{
    {"balanced", bot::Personality::BALANCED},
    {"reckless", bot::Personality::RECKLESS},
    {"tactical", bot::Personality::TACTICAL},
    {"vengeful", bot::Personality::VENGEFUL},
    {"knock-off", bot::Personality::KNOCK_OFF_ARTIST},
}};

inline constexpr std::array<std::pair<std::string_view, bot::SchemeRules>, 5> SCHEME_RULES{{
    {"none", bot::SchemeRules::NONE},
    {"shopper", bot::SchemeRules::SHOPPER},
    {"roper", bot::SchemeRules::ROPER},
    {"fort", bot::SchemeRules::FORT},
    {"bng", bot::SchemeRules::BNG},
}};

// The value `names` gives `name`; none for another.
template <typename Value, std::size_t COUNT>
[[nodiscard]] std::optional<Value> value_named(const std::array<std::pair<std::string_view, Value>, COUNT>& names,
                                               std::string_view name) {
    const auto found = std::ranges::find(names, name, &std::pair<std::string_view, Value>::first);
    return found == names.end() ? std::nullopt : std::optional(found->second);
}

}  // namespace wh::tools
