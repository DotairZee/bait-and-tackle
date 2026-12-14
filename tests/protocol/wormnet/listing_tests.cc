// SPDX-License-Identifier: GPL-3.0-or-later
// wh::protocol::wormnet::Listing: a hosted game's channel joined on IRC, the game
// listed, taken off at the start or on leaving, and every way it is not
// listed, against a scripted server. No sockets: the test answers each
// request the listing makes.
#include <wh/protocol/wormnet/irc.hh>
#include <wh/protocol/wormnet/listing.hh>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace wormnet = wh::protocol::wormnet;
namespace http = wormnet::http;
namespace irc = wormnet::irc;
using wormnet::BrowseRequest;
using wormnet::IrcClose;
using wormnet::IrcConnect;
using wormnet::IrcSend;
using wormnet::Listing;
using wormnet::ListingError;
using wormnet::ListingStep;

namespace {

constexpr std::string_view HOST = "wormnet.example";
constexpr std::string_view LOCAL_ADDRESS = "192.168.1.10";
constexpr std::string_view LOGIN_ANSWER =
    "HTTP/1.1 200 OK\r\n"
    "SetUserId: : 2\r\n"
    "Set-Cookie: snooper=true\r\n"
    "\r\n"
    "<CONNECT 54.220.28.168>\r\n";
constexpr std::string_view CREATED =
    "HTTP/1.1 200 OK\r\n"
    "SetGameId: : 1234\r\n"
    "\r\n";
constexpr std::string_view IRC_HOST = "54.220.28.168";
constexpr std::string_view WELCOME = ":wormnet1.team17.com 001 Worm :Welcome\r\n";
constexpr std::string_view JOINED = ":Worm!Username@192.168.1.10 JOIN :#AnythingGoes\r\n";
constexpr std::string_view CREATE_PATH =
    "Game.asp?Cmd=Create&Name=Rope%20race&HostIP=192.168.1.10&Nick=Worm&Pwd=1&Chan=AnythingGoes&Loc=-1&Type="
    "1686568960";

std::vector<std::uint8_t> bytes(std::string_view text) {
    std::vector<std::uint8_t> data(text.size());
    std::ranges::transform(text, data.begin(), [](char letter) { return std::bit_cast<std::uint8_t>(letter); });
    return data;
}

wormnet::ListingOptions options() {
    wormnet::ListingOptions made;
    made.host = std::string(HOST);
    made.game.name = "Rope race";
    made.game.nick = "Worm";
    made.game.password = true;
    made.game.channel = "#AnythingGoes";
    return made;
}

// The request for `path`, with the cookies the server set.
BrowseRequest get(std::string_view path, bool cookies = true) {
    std::vector<http::Cookie> jar;

    if (cookies) {
        jar.push_back({"snooper", "true"});
    }

    return wormnet::HttpGet{std::string(HOST), http::DEFAULT_PORT,
                            http::request_text(HOST, http::DEFAULT_PORT, path, http::Edition::STEAM, jar)};
}

BrowseRequest said(std::string_view line) { return IrcSend{std::string(line)}; }

const std::string& registration() {
    static const std::string LINES = irc::registration("ELSILRACLIHP", "Worm", {});
    return LINES;
}

// The login answered, from the local address.
void log_in(Listing& listing, std::string_view local_address = LOCAL_ADDRESS) {
    listing.start(0);
    REQUIRE(listing.take_requests() == std::vector{get(http::login_path(), false)});
    listing.http_answered(bytes(LOGIN_ANSWER), local_address, 100);
}

// On IRC, registered and welcomed: the JOIN asked for.
void welcomed(Listing& listing, std::string_view local_address = LOCAL_ADDRESS) {
    log_in(listing, local_address);
    REQUIRE(listing.step() == ListingStep::JOINING);
    REQUIRE(listing.take_requests() == std::vector<BrowseRequest>{IrcConnect{std::string(IRC_HOST), 6667}});
    listing.irc_connected();
    REQUIRE(listing.take_requests() == std::vector{said(registration())});
    listing.irc_received(bytes(WELCOME), 120);
    REQUIRE(listing.take_requests() == std::vector{said("JOIN #AnythingGoes\r\n")});
}

// Logged in and the channel joined: the Create asked for, at 150. Returns
// the requests, the Create's.
std::vector<BrowseRequest> joined(Listing& listing, std::string_view local_address = LOCAL_ADDRESS) {
    welcomed(listing, local_address);
    listing.irc_received(bytes(JOINED), 150);
    REQUIRE(listing.step() == ListingStep::CREATING);
    REQUIRE(listing.joined());
    return listing.take_requests();
}

const std::vector<BrowseRequest>& quit() {
    static const std::vector<BrowseRequest> LINES{said("QUIT\r\n"), IrcClose{}};
    return LINES;
}

// Logged in, joined and listed under 1234; IRC left as WA.exe leaves it.
void listed(Listing& listing) {
    REQUIRE(joined(listing) == std::vector{get(CREATE_PATH)});
    listing.http_answered(bytes(CREATED), LOCAL_ADDRESS, 200);
    REQUIRE(listing.step() == ListingStep::LISTED);
    REQUIRE(listing.take_requests() ==
            std::vector<BrowseRequest>{said("QUIT :Hosting a game: Rope race\r\n"), IrcClose{}});
}

}  // namespace

TEST_CASE("a game listed, then taken off at the start", "[wormnet-listing]") {
    Listing listing(options());
    CHECK(listing.step() == ListingStep::IDLE);
    listed(listing);
    CHECK(listing.error() == ListingError::NONE);
    CHECK(listing.game_id() == "1234");
    CHECK(listing.user_id() == "2");
    CHECK(listing.address() == LOCAL_ADDRESS);
    CHECK(listing.take_requests().empty());

    // Once only.
    listing.start(300);
    CHECK(listing.take_requests().empty());

    listing.close_game();
    CHECK(listing.step() == ListingStep::ENDED);
    CHECK(listing.error() == ListingError::NONE);
    CHECK(listing.take_requests() ==
          std::vector{get("Game.asp?Cmd=Close&GameID=1234&Name=Rope%20race&HostID=&GuestID=&GameType=0")});
    listing.http_answered(bytes("HTTP/1.1 200 OK\r\n\r\n"), LOCAL_ADDRESS, 400);
    listing.close_game();
    listing.leave();
    CHECK(listing.take_requests().empty());
}

TEST_CASE("a listed game left from its lobby", "[wormnet-listing]") {
    Listing listing(options());
    listed(listing);
    listing.leave();
    CHECK(listing.step() == ListingStep::ENDED);
    CHECK(listing.take_requests() == std::vector{get("Game.asp?Cmd=Failed&GameID=1234&UserID=2")});

    // Whether the server took it off is not looked at.
    listing.http_failed(300);
    CHECK(listing.step() == ListingStep::ENDED);
    CHECK(listing.error() == ListingError::NONE);
    CHECK(listing.take_requests().empty());
}

TEST_CASE("the game's own address, and the port beside it", "[wormnet-listing]") {
    wormnet::ListingOptions own = options();
    own.game.address = "no.address.for.you";
    own.game.port = 17012;
    Listing listing(own);
    // The loopback address the login came from does not matter.
    CHECK(joined(listing, "127.0.0.1") ==
          std::vector{get("Game.asp?Cmd=Create&Name=Rope%20race&HostIP=no.address.for.you:17012&Nick=Worm&Pwd=1&Chan="
                          "AnythingGoes&Loc=-1&Type=1686568960")});
}

TEST_CASE("an address WA.exe does not list", "[wormnet-listing]") {
    for (const std::string_view address : {"127.0.0.1", "0.0.0.0", ""}) {
        Listing listing(options());
        log_in(listing, address);
        CHECK(listing.step() == ListingStep::ENDED);
        CHECK(listing.error() == ListingError::UNLISTABLE_ADDRESS);
        CHECK(listing.take_requests().empty());
    }
}

TEST_CASE("the login failing or refused", "[wormnet-listing]") {
    Listing unreachable(options());
    unreachable.start(0);
    static_cast<void>(unreachable.take_requests());
    unreachable.http_failed(100);
    CHECK(unreachable.step() == ListingStep::ENDED);
    CHECK(unreachable.error() == ListingError::SERVER_UNREACHABLE);

    Listing refused(options());
    refused.start(0);
    static_cast<void>(refused.take_requests());
    refused.http_answered(bytes("HTTP/1.1 200 OK\r\nError: : Banned\r\n\r\n"), LOCAL_ADDRESS, 100);
    CHECK(refused.error() == ListingError::SERVER_REFUSED);
    CHECK(refused.server_message() == "Banned");
    CHECK(refused.take_requests().empty());

    Listing missing(options());
    missing.start(0);
    static_cast<void>(missing.take_requests());
    missing.http_answered(bytes("HTTP/1.1 404 Not Found\r\n\r\n"), LOCAL_ADDRESS, 100);
    CHECK(missing.error() == ListingError::SERVER_REFUSED);
    CHECK(missing.server_message().empty());
}

TEST_CASE("a Create the server refuses", "[wormnet-listing]") {
    for (const std::string_view answer : {"HTTP/1.1 200 OK\r\nError: : No hosting here\r\nSetGameId: : 9\r\n\r\n",
                                          "HTTP/1.1 200 OK\r\nServerInformation: : No hosting here\r\n\r\n"}) {
        Listing listing(options());
        joined(listing);
        listing.http_answered(bytes(answer), LOCAL_ADDRESS, 200);
        CHECK(listing.step() == ListingStep::ENDED);
        CHECK(listing.error() == ListingError::SERVER_REFUSED);
        CHECK(listing.server_message() == "No hosting here");
        CHECK(listing.game_id().empty());
    }
}

TEST_CASE("a Create without a game id times out after 30 s", "[wormnet-listing]") {
    for (const std::string_view answer :
         {"HTTP/1.1 200 OK\r\nSetGameId: : \r\n\r\n", "HTTP/1.1 200 OK\r\n\r\n", "failed"}) {
        Listing listing(options());
        listing.tick(100'000);
        CHECK(listing.step() == ListingStep::IDLE);
        joined(listing);

        if (answer == "failed") {
            listing.http_failed(200);
        } else {
            listing.http_answered(bytes(answer), LOCAL_ADDRESS, 200);
        }

        // Timer 7 counts from the Create, made at the JOIN's answer (150).
        listing.tick(150 + wormnet::CREATE_TIME_LIMIT);
        CHECK(listing.step() == ListingStep::CREATING);
        listing.tick(150 + wormnet::CREATE_TIME_LIMIT + 1);
        CHECK(listing.step() == ListingStep::ENDED);
        CHECK(listing.error() == ListingError::TIMED_OUT);
        CHECK(listing.take_requests() == quit());
    }
}

TEST_CASE("a game left or timed out before its Create came back is taken off", "[wormnet-listing]") {
    Listing left(options());
    joined(left);
    left.leave();
    CHECK(left.step() == ListingStep::ENDED);
    CHECK(left.error() == ListingError::NONE);
    CHECK(left.take_requests() == quit());
    left.http_answered(bytes(CREATED), LOCAL_ADDRESS, 200);
    CHECK(left.step() == ListingStep::ENDED);
    CHECK(left.take_requests() == std::vector{get("Game.asp?Cmd=Failed&GameID=1234&UserID=2")});

    Listing late(options());
    joined(late);
    late.tick(150 + wormnet::CREATE_TIME_LIMIT + 1);
    CHECK(late.error() == ListingError::TIMED_OUT);
    CHECK(late.take_requests() == quit());
    late.http_answered(bytes(CREATED), LOCAL_ADDRESS, 40'000);
    CHECK(late.take_requests() == std::vector{get("Game.asp?Cmd=Failed&GameID=1234&UserID=2")});

    // One whose Create got no id is not taken off.
    for (const std::string_view answer : {"HTTP/1.1 200 OK\r\n\r\n", "HTTP/1.1 200 OK\r\nSetGameId: : \r\n\r\n"}) {
        Listing nothing(options());
        joined(nothing);
        nothing.leave();
        nothing.http_answered(bytes(answer), LOCAL_ADDRESS, 200);
        CHECK(nothing.take_requests() == quit());
    }

    // One left while logging in never creates the game.
    for (const bool answered : {true, false}) {
        Listing early(options());
        early.start(0);
        static_cast<void>(early.take_requests());
        early.leave();

        if (answered) {
            early.http_answered(bytes(LOGIN_ANSWER), LOCAL_ADDRESS, 100);
        } else {
            early.http_failed(100);
        }

        CHECK(early.take_requests().empty());
        CHECK(early.step() == ListingStep::ENDED);
        CHECK(early.error() == ListingError::NONE);
    }
}

TEST_CASE("a game id of 40 bytes is listed as none", "[wormnet-listing]") {
    Listing listing(options());
    joined(listing);
    const std::string long_id(40, '7');
    listing.http_answered(bytes("HTTP/1.1 200 OK\r\nSetGameId: : " + long_id + "\r\n\r\n"), LOCAL_ADDRESS, 200);
    CHECK(listing.step() == ListingStep::LISTED);
    CHECK(listing.game_id().empty());
    CHECK(listing.take_requests() ==
          std::vector<BrowseRequest>{said("QUIT :Hosting a game: Rope race\r\n"), IrcClose{}});
    listing.close_game();
    CHECK(listing.take_requests() ==
          std::vector{get("Game.asp?Cmd=Close&GameID=&Name=Rope%20race&HostID=&GuestID=&GameType=0")});
}

TEST_CASE("a game's channel is joined on IRC before its Create, and left once it is listed", "[wormnet-listing]") {
    Listing listing(options());
    welcomed(listing);

    // Other lines while it joins: the server's own, someone else's JOIN, a
    // PING answered, a line in two pieces.
    listing.irc_received(bytes(":wormnet1.team17.com 375 Worm :- Message of the day\r\n"), 130);
    listing.irc_received(bytes(":Someone!u@h JOIN :#AnythingGoes\r\nPING :wormnet1.team17.com\r\n"), 130);
    CHECK(listing.step() == ListingStep::JOINING);
    CHECK(listing.take_requests() == std::vector{said("PONG wormnet1.team17.com \r\n")});
    listing.irc_received(bytes(":WORM!Username@192.168.1.10 JO"), 140);
    CHECK(listing.take_requests().empty());

    // The nick is the server's to spell.
    listing.irc_received(bytes("IN :#AnythingGoes\r\n"), 150);
    CHECK(listing.joined());
    CHECK(listing.nick() == "Worm");
    CHECK(listing.take_requests() == std::vector{get(CREATE_PATH)});

    // Still on IRC while the Create is answered: a PING is answered, the
    // rest let be.
    listing.irc_received(bytes("PING :s\r\n:Worm!u@h JOIN :#AnythingGoes\r\n:s 474 Worm #AnythingGoes :No\r\n"), 160);
    CHECK(listing.step() == ListingStep::CREATING);
    CHECK(listing.take_requests() == std::vector{said("PONG s \r\n")});
    listing.irc_connected();
    CHECK(listing.take_requests().empty());

    listing.http_answered(bytes(CREATED), LOCAL_ADDRESS, 200);
    CHECK(listing.take_requests() ==
          std::vector<BrowseRequest>{said("QUIT :Hosting a game: Rope race\r\n"), IrcClose{}});

    // Once left, IRC is not heard.
    listing.irc_received(bytes("PING :s\r\n"), 300);
    listing.irc_failed(300);
    CHECK(listing.step() == ListingStep::LISTED);
    CHECK(listing.take_requests().empty());
}

TEST_CASE("a line from the IRC server with no command is passed over", "[wormnet-listing]") {
    Listing listing(options());
    welcomed(listing);

    listing.irc_received(bytes(":wormnet1.team17.com\r\n"), 130);
    CHECK(listing.step() == ListingStep::JOINING);
    CHECK(listing.take_requests().empty());

    listing.irc_received(bytes(JOINED), 150);
    CHECK(listing.step() == ListingStep::CREATING);
    CHECK(listing.take_requests() == std::vector{get(CREATE_PATH)});
}

TEST_CASE("a taken nick is tried again with a digit, and the Create names the nick that joined", "[wormnet-listing]") {
    Listing listing(options());
    log_in(listing);
    static_cast<void>(listing.take_requests());
    listing.irc_connected();
    static_cast<void>(listing.take_requests());

    listing.irc_received(bytes(":s 433 * Worm :Nickname is already in use\r\n"), 110);
    CHECK(listing.take_requests() == std::vector{said("NICK Worm1 \r\n")});
    listing.irc_received(bytes(":s 432 * Worm1 :Erroneous nickname\r\n"), 110);
    CHECK(listing.take_requests() == std::vector{said("NICK Worm2 \r\n")});
    listing.irc_received(bytes(":s 436 * Worm2 :Nickname collision\r\n:s 001 Worm3 :Welcome\r\n"), 120);
    CHECK(listing.take_requests() == std::vector{said("NICK Worm3 \r\n"), said("JOIN #AnythingGoes\r\n")});

    // A JOIN of the nick asked for before is someone else's.
    listing.irc_received(bytes(":Worm!u@h JOIN :#AnythingGoes\r\n"), 130);
    CHECK(listing.step() == ListingStep::JOINING);
    listing.irc_received(bytes(":Worm3!u@h JOIN :#AnythingGoes\r\n"), 150);
    CHECK(listing.nick() == "Worm3");
    CHECK(listing.take_requests() ==
          std::vector{get("Game.asp?Cmd=Create&Name=Rope%20race&HostIP=192.168.1.10&Nick=Worm3&Pwd=1&Chan=AnythingGoes&"
                          "Loc=-1&Type=1686568960")});
}

TEST_CASE("a channel named without its '#' is joined with one", "[wormnet-listing]") {
    wormnet::ListingOptions bare = options();
    bare.game.channel = "AnythingGoes";
    Listing listing(bare);
    log_in(listing);
    listing.irc_connected();
    static_cast<void>(listing.take_requests());
    listing.irc_received(bytes(WELCOME), 120);
    CHECK(listing.take_requests() == std::vector{said("JOIN #AnythingGoes\r\n")});
}

TEST_CASE("an IRC side that fails leaves IRC and creates the game without it", "[wormnet-listing]") {
    // Each way, with what is sent before the Create.
    struct Failure {
        std::string_view lines;
        std::vector<BrowseRequest> sent;
    };

    const std::vector<Failure> failures{
        {":s 465 * :You are banned\r\n", quit()},
        {":s 474 Worm #AnythingGoes :Cannot join channel (+b)\r\n", quit()},
        {":s 403 Worm #AnythingGoes :No such channel\r\n", quit()},
        {":s 405 Worm #AnythingGoes :Too many channels\r\n", quit()},
        {":s 471 Worm #AnythingGoes :Channel is full\r\n", quit()},
        {":s 473 Worm #AnythingGoes :Invite only\r\n", quit()},
        {":s 475 Worm #AnythingGoes :Bad key\r\n", quit()},
        {"ERROR :Closing Link\r\n", {IrcClose{}}},
    };

    for (const Failure& failure : failures) {
        Listing listing(options());
        welcomed(listing);
        listing.irc_received(bytes(failure.lines), 150);
        CHECK(listing.step() == ListingStep::CREATING);
        CHECK_FALSE(listing.joined());
        std::vector<BrowseRequest> expected = failure.sent;
        expected.push_back(get(CREATE_PATH));
        CHECK(listing.take_requests() == expected);

        // Listed without IRC to leave.
        listing.http_answered(bytes(CREATED), LOCAL_ADDRESS, 200);
        CHECK(listing.step() == ListingStep::LISTED);
        CHECK(listing.take_requests().empty());
    }
}

TEST_CASE("every nick refused, the game is created under the player's", "[wormnet-listing]") {
    Listing listing(options());
    log_in(listing);
    listing.irc_connected();
    static_cast<void>(listing.take_requests());

    for (int attempt = 1; attempt <= 9; ++attempt) {
        listing.irc_received(bytes(":s 433 * x :Nickname is already in use\r\n"), 110);
        CHECK(listing.take_requests() == std::vector{said(std::format("NICK Worm{} \r\n", attempt))});
    }

    listing.irc_received(bytes(":s 433 * x :Nickname is already in use\r\n:s 001 Worm9 :Welcome\r\n"), 110);
    CHECK(listing.nick() == "Worm");
    std::vector<BrowseRequest> expected = quit();
    expected.push_back(get(CREATE_PATH));
    CHECK(listing.take_requests() == expected);
}

TEST_CASE("an IRC connection refused or lost while joining, the game is created without it", "[wormnet-listing]") {
    for (const bool connected : {false, true}) {
        Listing listing(options());
        log_in(listing);
        static_cast<void>(listing.take_requests());

        if (connected) {
            listing.irc_connected();
            static_cast<void>(listing.take_requests());
        }

        listing.irc_failed(130);
        CHECK(listing.step() == ListingStep::CREATING);
        CHECK(listing.take_requests() == std::vector{get(CREATE_PATH)});

        // The connection is gone: nothing is said on it, nothing ends it.
        listing.irc_connected();
        listing.irc_received(bytes(WELCOME), 140);
        listing.irc_failed(140);
        listing.http_answered(bytes(CREATED), LOCAL_ADDRESS, 200);
        CHECK(listing.step() == ListingStep::LISTED);
        CHECK(listing.take_requests().empty());
    }
}

TEST_CASE("IRC lost or closed by the server after the JOIN does not stop the Create", "[wormnet-listing]") {
    Listing lost(options());
    joined(lost);
    lost.irc_failed(160);
    CHECK(lost.step() == ListingStep::CREATING);
    lost.http_answered(bytes(CREATED), LOCAL_ADDRESS, 200);
    CHECK(lost.step() == ListingStep::LISTED);
    CHECK(lost.take_requests().empty());

    Listing closed(options());
    joined(closed);
    closed.irc_received(bytes("ERROR :Closing Link\r\nPING :s\r\n"), 160);
    CHECK(closed.step() == ListingStep::CREATING);
    CHECK(closed.take_requests() == std::vector<BrowseRequest>{IrcClose{}});
    closed.http_answered(bytes(CREATED), LOCAL_ADDRESS, 200);
    CHECK(closed.take_requests().empty());
}

TEST_CASE("a JOIN that does not come within the IRC time limit, the game is created without it", "[wormnet-listing]") {
    Listing listing(options());
    welcomed(listing);

    // The time counts from the login's answer (100), when IRC was asked for.
    listing.tick(100 + wormnet::IRC_TIME_LIMIT - 1);
    CHECK(listing.step() == ListingStep::JOINING);
    CHECK(listing.take_requests().empty());
    listing.tick(100 + wormnet::IRC_TIME_LIMIT);
    CHECK(listing.step() == ListingStep::CREATING);
    std::vector<BrowseRequest> expected = quit();
    expected.push_back(get(CREATE_PATH));
    CHECK(listing.take_requests() == expected);

    // The Create's own 30 s count from then.
    listing.tick(100 + wormnet::IRC_TIME_LIMIT + wormnet::CREATE_TIME_LIMIT);
    CHECK(listing.step() == ListingStep::CREATING);
}

TEST_CASE("a login that names no IRC server creates the game at once", "[wormnet-listing]") {
    Listing listing(options());
    listing.start(0);
    static_cast<void>(listing.take_requests());
    listing.irc_connected();
    listing.irc_received(bytes(WELCOME), 50);
    listing.irc_failed(50);
    CHECK(listing.take_requests().empty());

    listing.http_answered(bytes("HTTP/1.1 200 OK\r\nSetUserId: : 2\r\nSet-Cookie: snooper=true\r\n\r\n"), LOCAL_ADDRESS,
                          100);
    CHECK(listing.step() == ListingStep::CREATING);
    CHECK_FALSE(listing.joined());
    CHECK(listing.take_requests() == std::vector{get(CREATE_PATH)});
}

TEST_CASE("a game left while its channel is joined leaves IRC and creates nothing", "[wormnet-listing]") {
    Listing listing(options());
    welcomed(listing);
    listing.leave();
    CHECK(listing.step() == ListingStep::ENDED);
    CHECK(listing.error() == ListingError::NONE);
    CHECK(listing.take_requests() == quit());

    listing.irc_received(bytes(JOINED), 150);
    listing.tick(100 + wormnet::IRC_TIME_LIMIT);
    CHECK(listing.take_requests().empty());
}
