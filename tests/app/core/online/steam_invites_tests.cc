// SPDX-License-Identifier: GPL-3.0-or-later
// Steam's invitations (online/steam_invites.hh), the helper played by a
// script of the test's: no test runs the real one or reaches Steam.
#include <online/steam_invites.hh>

#include <wh/steam/friends.hh>

#include <support/temp_folder.hh>
#include <support/waiting.hh>

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

using wh::app::ASK_FRIENDS_EVERY;
using wh::app::SteamInvites;
using wh::steam::SteamStep;

TEST_CASE("with no Steam helper beside the app there are no Steam invitations", "[app]") {
    const wh::testing::TempFolder folder("wh-app-core-tests");
    SteamInvites invites;
    invites.start(folder.root() / "bait-and-tackle-steam");
    invites.follow("wa://192.0.2.7:17011", true, 0);
    CHECK_FALSE(invites.ready());
    CHECK(invites.friends().step() == SteamStep::STARTING);
}

#ifndef _WIN32
namespace {

// A helper that does what `script`, a shell's, says.
std::filesystem::path helper(const wh::testing::TempFolder& folder, const std::string& script) {
    const std::filesystem::path file = folder.root() / "bait-and-tackle-steam";
    std::ofstream(file) << "#!/bin/sh\n" << script;
    std::filesystem::permissions(file, std::filesystem::perms::owner_all);
    return file;
}

}  // namespace

TEST_CASE("the friends come while their window shows, one is invited to the game, and an invitation is joined by",
          "[app]") {
    const wh::testing::TempFolder folder("wh-app-core-tests");
    SteamInvites invites;
    // It lists the game it was offered as a friend's name, and answers an
    // invitation as if its friend sent one back.
    invites.start(helper(folder, R"(
echo 'ready Ola'
while read -r word rest; do
    case "$word" in
    offer) game="$rest" ;;
    friends) echo 'friend 7 playing Ewa'; echo "friend 9 online $game"; echo 'friends-end' ;;
    invite) echo "join wa://192.0.2.9:17011?gameid=$rest" ;;
    esac
done
)"));
    std::uint64_t now_ms = 0;
    bool listing = false;
    const auto until = [&](const auto& done) {
        return wh::test::until([&] {
            invites.follow("wa://192.0.2.7:17011", listing, ++now_ms);
            return done();
        });
    };
    REQUIRE(until([&] { return invites.ready(); }));
    CHECK(invites.friends().word() == "Ola");
    CHECK(invites.friends().friends().empty());

    listing = true;
    REQUIRE(until([&] { return invites.friends().friends().size() == 2; }));
    CHECK(invites.friends().friends().front().name == "Ewa");
    CHECK(invites.friends().friends().back().name == "wa://192.0.2.7:17011");
    CHECK(now_ms < ASK_FRIENDS_EVERY);

    invites.friends().invite(7);
    std::string joined;
    REQUIRE(until([&] {
        joined = invites.friends().take_join().value_or("");
        return !joined.empty();
    }));
    CHECK(joined == "wa://192.0.2.9:17011?gameid=7");
}

TEST_CASE("a Steam helper that ends leaves no invitations, and the app goes on", "[app]") {
    const wh::testing::TempFolder folder("wh-app-core-tests");
    SteamInvites invites;
    invites.start(helper(folder, "echo 'ready Ola'\n"));
    bool was_ready = false;
    std::uint64_t now_ms = 0;
    CHECK(wh::test::until([&] {
        invites.follow("", false, ++now_ms);
        was_ready = was_ready || invites.friends().step() == SteamStep::READY;
        return was_ready && !invites.ready();
    }));
}
#endif
