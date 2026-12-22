// SPDX-License-Identifier: GPL-3.0-or-later
// wh::steam::Friends -- the app's side of its talk with the Steam helper, a
// program of its own that alone is linked with Steam's library: the lines
// the app says to it, and what its lines say of Steam. The lines go over
// the helper's standard input and output, a whole line each:
//
//   the app:     offer LINK, offer, friends, invite ID
//   the helper:  ready NAME, failed REASON, friend ID online|playing NAME,
//                friends-end, invited ID, not-invited ID, join LINK
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wh::steam {

// The most friends the app lists.
inline constexpr std::size_t MOST_FRIENDS = 500;

struct Friend {
    std::uint64_t id = 0;
    std::string name;
    // Whether Bait & Tackle runs there.
    bool playing = false;
    // Whether an invitation went out to them for the game on offer.
    bool invited = false;

    friend bool operator==(const Friend&, const Friend&) = default;
};

enum class SteamStep : std::uint8_t {
    STARTING,  // the helper has not said how Steam stands
    READY,
    FAILED,
};

class Friends {
public:
    // Players may join the game `link` names; an empty one, no game any
    // more. The same as before says nothing.
    void offer(std::string_view link);

    // Asks for the friends who are online.
    void ask();

    // Invites the friend `id`, one of those listed, to the game on offer.
    void invite(std::uint64_t id);

    // A line of the helper's. One it has no such line for says nothing.
    void heard(std::string_view line);

    // The lines to say to the helper, once.
    [[nodiscard]] std::vector<std::string> take_lines();

    // The link of a game a friend's invitation was accepted for, once.
    [[nodiscard]] std::optional<std::string> take_join();

    [[nodiscard]] SteamStep step() const { return step_; }

    // The player's name on Steam once ready, or why Steam failed.
    [[nodiscard]] const std::string& word() const { return word_; }

    // The friends of the last whole list, those who play first, each group
    // by name.
    [[nodiscard]] const std::vector<Friend>& friends() const { return friends_; }

private:
    void list_ended();

    SteamStep step_ = SteamStep::STARTING;
    std::string word_;
    std::string offered_;
    std::vector<std::string> lines_;
    std::vector<Friend> friends_;
    // The friends of a list still coming.
    std::vector<Friend> coming_;
    std::optional<std::string> join_;
};

}  // namespace wh::steam
