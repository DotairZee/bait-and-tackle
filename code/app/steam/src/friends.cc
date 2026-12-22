// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/steam/friends.hh>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

namespace wh::steam {

namespace {

// The first word of `line`, which is left with what follows it.
std::string_view take_word(std::string_view& line) {
    const std::string_view word = line.substr(0, line.find(' '));
    line.remove_prefix(std::min(word.size() + 1, line.size()));
    return word;
}

std::optional<std::uint64_t> id_of(std::string_view text) {
    std::uint64_t id = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), id);
    return error == std::errc{} && end == text.data() + text.size() && id != 0 ? std::optional(id) : std::nullopt;
}

}  // namespace

void Friends::offer(std::string_view link) {
    if (link == offered_) {
        return;
    }

    offered_ = link;
    lines_.push_back(link.empty() ? std::string("offer") : std::format("offer {}", link));
    for (Friend& each : friends_) {
        each.invited = false;
    }
}

void Friends::ask() { lines_.emplace_back("friends"); }

void Friends::invite(std::uint64_t id) {
    if (std::ranges::contains(friends_, id, &Friend::id)) {
        lines_.push_back(std::format("invite {}", id));
    }
}

void Friends::heard(std::string_view line) {
    const std::string_view word = take_word(line);
    if (word == "ready") {
        step_ = SteamStep::READY;
        word_ = line;
    } else if (word == "failed") {
        step_ = SteamStep::FAILED;
        word_ = line;
    } else if (word == "friend") {
        const std::optional<std::uint64_t> id = id_of(take_word(line));
        const std::string_view state = take_word(line);
        if (id && (state == "online" || state == "playing") && coming_.size() < MOST_FRIENDS) {
            coming_.push_back({.id = *id, .name = std::string(line), .playing = state == "playing", .invited = false});
        }
    } else if (word == "friends-end") {
        list_ended();
    } else if (word == "invited" || word == "not-invited") {
        const auto found = std::ranges::find(friends_, id_of(line).value_or(0), &Friend::id);
        if (found != friends_.end()) {
            found->invited = word == "invited";
        }
    } else if (word == "join") {
        join_ = std::string(line);
    }
}

void Friends::list_ended() {
    for (Friend& each : coming_) {
        const auto before = std::ranges::find(friends_, each.id, &Friend::id);
        each.invited = before != friends_.end() && before->invited;
    }

    std::ranges::sort(coming_, {}, [](const Friend& each) {
        return std::tuple(!each.playing, std::string_view(each.name), each.id);
    });
    friends_ = std::exchange(coming_, {});
}

std::vector<std::string> Friends::take_lines() { return std::exchange(lines_, {}); }

std::optional<std::string> Friends::take_join() { return std::exchange(join_, std::nullopt); }

}  // namespace wh::steam
