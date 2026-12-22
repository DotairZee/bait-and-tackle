// SPDX-License-Identifier: GPL-3.0-or-later
// The lines the app and its Steam helper exchange (wh/steam/friends.hh).
#include <wh/steam/friends.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <vector>

using wh::steam::Friend;
using wh::steam::Friends;
using wh::steam::SteamStep;

namespace {

using Lines = std::vector<std::string>;

void hear(Friends& steam, const Lines& lines) {
    for (const std::string& line : lines) {
        steam.heard(line);
    }
}

}  // namespace

TEST_CASE("the helper says whether Steam runs, and the player's name there", "[steam]") {
    Friends steam;
    CHECK(steam.step() == SteamStep::STARTING);
    steam.heard("ready Ola the Great");
    CHECK(steam.step() == SteamStep::READY);
    CHECK(steam.word() == "Ola the Great");
    steam.heard("failed Steam is not running");
    CHECK(steam.step() == SteamStep::FAILED);
    CHECK(steam.word() == "Steam is not running");
}

TEST_CASE("the friends online are listed whole, those who play first, each group by name", "[steam]") {
    Friends steam;
    steam.ask();
    CHECK(steam.take_lines() == Lines{"friends"});
    hear(steam, {"friend 3 online Zoe", "friend 5 playing Kim Lee", "friend 4 online Ann"});
    // Not before the list is whole.
    CHECK(steam.friends().empty());
    steam.heard("friends-end");
    const std::vector<Friend> expected{{.id = 5, .name = "Kim Lee", .playing = true, .invited = false},
                                       {.id = 4, .name = "Ann", .playing = false, .invited = false},
                                       {.id = 3, .name = "Zoe", .playing = false, .invited = false}};
    CHECK(steam.friends() == expected);
    // The next one takes its place.
    steam.heard("friends-end");
    CHECK(steam.friends().empty());
}

TEST_CASE("lines that name no friend, and those past the most, are passed over", "[steam]") {
    Friends steam;
    hear(steam, {"friend", "friend x online Ann", "friend 0 online Ann", "friend 7x online Ann", "friend 7 away Ann",
                 "", "hello there", "friends-end"});
    CHECK(steam.friends().empty());
    for (std::size_t id = 1; id <= wh::steam::MOST_FRIENDS + 1; ++id) {
        steam.heard(std::format("friend {} online A", id));
    }

    steam.heard("friends-end");
    CHECK(steam.friends().size() == wh::steam::MOST_FRIENDS);
}

TEST_CASE("a friend listed is invited to the game on offer, and marked once Steam took it", "[steam]") {
    Friends steam;
    hear(steam, {"friend 5 online Kim", "friends-end"});
    steam.offer("wa://a:1?gameid=5");
    steam.offer("wa://a:1?gameid=5");
    steam.invite(5);
    steam.invite(6);
    CHECK(steam.take_lines() == Lines{"offer wa://a:1?gameid=5", "invite 5"});
    CHECK(steam.take_lines().empty());

    hear(steam, {"invited 6", "invited", "not-invited 5"});
    CHECK_FALSE(steam.friends().front().invited);
    steam.heard("invited 5");
    CHECK(steam.friends().front().invited);
    // The mark stays as the friends are listed again, until the game is
    // another or none.
    hear(steam, {"friend 5 playing Kim", "friends-end"});
    CHECK(steam.friends().front().invited);
    steam.offer("");
    CHECK_FALSE(steam.friends().front().invited);
    CHECK(steam.take_lines() == Lines{"offer"});
}

TEST_CASE("the link of an invitation accepted is taken once", "[steam]") {
    Friends steam;
    CHECK(steam.take_join() == std::nullopt);
    steam.heard("join wa://a:1?gameid=5&game=b");
    CHECK(steam.take_join() == "wa://a:1?gameid=5&game=b");
    CHECK(steam.take_join() == std::nullopt);
}
