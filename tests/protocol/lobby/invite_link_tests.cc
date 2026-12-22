// SPDX-License-Identifier: GPL-3.0-or-later
// The line of text that invites a player to a hosted game
// (wh/protocol/lobby/invite_link.hh).
#include <wh/protocol/lobby/invite_link.hh>

#include <catch2/catch_test_macros.hpp>

#include <format>
#include <optional>
#include <string>
#include <string_view>

using wh::protocol::lobby::InviteLink;
using wh::protocol::lobby::link_text;
using wh::protocol::lobby::MOST_LINK_ADDRESS;
using wh::protocol::lobby::MOST_LINK_NAME;
using wh::protocol::lobby::read_link;

TEST_CASE("a game's link names its address, its id and its names, and reads back the same", "[lobby][invite]") {
    const InviteLink online{
        .address = "proxy.example.net", .port = 9301, .id = 1234567, .name = "Ola's 100% game", .host = "Ola-1"};
    CHECK(link_text(online) == "wa://proxy.example.net:9301?gameid=1234567&game=Ola%27s%20100%25%20game&host=Ola-1");
    CHECK(read_link(link_text(online)) == online);

    // A game on the local network has no id of its own.
    const InviteLink local{.address = "192.0.2.7", .port = 17011, .id = {}, .name = "", .host = ""};
    CHECK(link_text(local) == "wa://192.0.2.7:17011?gameid=extern&game=&host=");
    CHECK(read_link(link_text(local)) == local);
}

TEST_CASE("a link's name keeps letters and digits and escapes all else", "[lobby][invite]") {
    const InviteLink link{.address = "a", .port = 1, .id = 5, .name = "azAZ09`{@[/:", .host = ""};
    CHECK(link_text(link) == "wa://a:1?gameid=5&game=azAZ09%60%7B%40%5B%2F%3A&host=");
    CHECK(read_link(link_text(link)) == link);
    CHECK(read_link("wa://a:1?gameid=5&game=b>c").value().name == "b");
    CHECK(read_link("wa://a:1?gameid=5&game=b<c").value().name == "b");
}

TEST_CASE("a link is found among a chat line's words, the first that names a game", "[lobby][invite]") {
    const InviteLink expected{.address = "192.0.2.7", .port = 17011, .id = 5, .name = {}, .host = {}};
    for (const std::string_view text :
         {"wa://192.0.2.7:17011?gameid=5", "come on: wa://192.0.2.7:17011?gameid=5 now!",
          "<wa://192.0.2.7:17011?gameid=5>", "\"wa://192.0.2.7:17011?gameid=5\"", "wa://192.0.2.7:17011?gameid=5\n",
          "wa:// wa://nowhere wa://192.0.2.7:17011?gameid=5&scheme=Pf"}) {
        CAPTURE(text);
        CHECK(read_link(text) == expected);
    }
}

TEST_CASE("text that names no place to join is no link", "[lobby][invite]") {
    for (const std::string& text :
         {std::string(), std::string("hello"), std::string("wa://"), std::string("wa://192.0.2.7:17011"),
          std::string("wa://192.0.2.7?gameid=5"), std::string("wa://:17011?gameid=5"),
          std::string("wa://a/b:17011?gameid=5"), std::string("wa://a:0?gameid=5"),
          std::string("wa://a:70000?gameid=5"), std::string("wa://a:1x?gameid=5"), std::string("wa://a:1?"),
          std::string("wa://a:1?game=b"), std::string("wa://a:1?gameid="), std::string("wa://a:1?gameid=-5"),
          std::string("wa://a:1?gameid=99999999999"), std::string("wa://a:1?gameid=other"),
          std::format("wa://{}:1?gameid=5", std::string(MOST_LINK_ADDRESS + 1, 'a'))}) {
        CAPTURE(text);
        CHECK(read_link(text) == std::nullopt);
    }

    CHECK(read_link(std::format("wa://{}:1?gameid=5", std::string(MOST_LINK_ADDRESS, 'a'))).has_value());
}

TEST_CASE("a link's names are read as far as they are names", "[lobby][invite]") {
    const auto name = [](std::string_view field) {
        const auto link = read_link(std::format("wa://a:1?gameid=5&game={}", field));
        REQUIRE(link.has_value());
        return link->name;
    };
    CHECK(name("Big%20Match") == "Big Match");
    CHECK(name("100%") == "100%");
    CHECK(name("100%2") == "100%2");
    CHECK(name("%zz%4fla") == "%zzOla");
    CHECK(name("a%0Ab").empty());
    CHECK(name("a%7Fb").empty());
    CHECK(name(std::string(MOST_LINK_NAME + 5, 'n')) == std::string(MOST_LINK_NAME, 'n'));
}
