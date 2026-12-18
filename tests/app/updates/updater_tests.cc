// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/updates/install.hh>
#include <wh/updates/sha256.hh>
#include <wh/updates/updater.hh>

#include <support/temp_folder.hh>

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>

using wh::updates::Install;
using wh::updates::InstallKind;
using wh::updates::UpdateNews;
using wh::updates::Updater;
using wh::updates::UpdaterOptions;
using wh::updates::UpdateState;

namespace {

constexpr std::string_view RELEASE_URL = "https://example.invalid/releases/download/nightly/";
constexpr std::string_view NEW_APPIMAGE = "the new AppImage";

std::string contents(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

// A release on disk, which the fetch reads in place of GitHub: the tests
// never reach a real server (docs/rules.md, rule 11).
struct Release {
    explicit Release(const std::filesystem::path& root) : folder(root / "release") {
        std::filesystem::create_directories(folder);
    }

    void offer(std::string_view version, bool with_appimage, std::string_view sha256 = {}) const {
        std::ofstream(folder / "BaitAndTackle-x86_64.AppImage", std::ios::binary) << NEW_APPIMAGE;
        const std::string sum =
            sha256.empty() ? wh::updates::sha256_of(std::as_bytes(std::span(NEW_APPIMAGE))) : std::string(sha256);
        std::ofstream manifest(folder / "bait-and-tackle-update.txt", std::ios::binary);
        manifest << "version " << version << "\nbased-on 0.1.1\n";
        if (with_appimage) {
            manifest << std::format("file BaitAndTackle-x86_64.AppImage {} {}\n", NEW_APPIMAGE.size(), sum);
        }
    }

    // Reads `url`'s file from the folder, counting the fetches.
    wh::updates::Fetch fetch() {
        return [this](const std::string& url, const std::filesystem::path& to,
                      int /*seconds*/) -> std::expected<void, std::string> {
            fetches.fetch_add(1);
            if (!reachable.load()) {
                return std::unexpected("no network");
            }
            const std::filesystem::path from = folder / url.substr(RELEASE_URL.size());
            std::error_code error;
            std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, error);
            if (error) {
                return std::unexpected("not found");
            }
            return {};
        };
    }

    std::filesystem::path folder;
    std::atomic<int> fetches = 0;
    std::atomic<bool> reachable = true;
};

struct Fixture {
    Fixture() : temp("wh-updater"), release(temp.root()), image(temp.root() / "BaitAndTackle-x86_64.AppImage") {
        std::ofstream(image, std::ios::binary) << "the old AppImage";
    }

    std::unique_ptr<Updater> updater(InstallKind kind = InstallKind::APPIMAGE) {
        Install install;
        if (kind == InstallKind::APPIMAGE) {
            install = {.kind = kind, .file = "BaitAndTackle-x86_64.AppImage", .where = image, .all_users = false};
        }
        return std::make_unique<Updater>(UpdaterOptions{.version = "0.2.0",
                                                        .base_url = std::string(RELEASE_URL),
                                                        .folder = temp.root() / "Updates",
                                                        .install = install,
                                                        .fetch = release.fetch()});
    }

    wh::testing::TempFolder temp;
    Release release;
    std::filesystem::path image;
};

// Follows `updater` at `now_ms` until a check or download has ended: what
// that moment's following found. An idle updater has nothing under way, as
// `follow` and `check_now` start their checks before they return, so it has
// settled: waiting on it spent 5000 sleeps, past the test's minute on Windows,
// whose millisecond sleeps last a clock tick of about 16.
UpdateNews follow_until_settled(Updater& updater, std::uint64_t now_ms, bool checking = true, bool automatic = false) {
    UpdateNews news = updater.follow(now_ms, checking, automatic);
    for (int tries = 0; tries < 5000; ++tries) {
        const UpdateState state = updater.status().state;
        if (news != UpdateNews::NONE || (state != UpdateState::CHECKING && state != UpdateState::DOWNLOADING)) {
            return news;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        news = updater.follow(now_ms, checking, automatic);
    }
    return news;
}

}  // namespace

TEST_CASE("the first check waits for the app to have run a while, and the next for six hours", "[app]") {
    Fixture fixture;
    fixture.release.offer("0.2.0", true);
    const auto updater = fixture.updater();
    CHECK(updater->follow(0, true, false) == UpdateNews::NONE);
    CHECK(updater->follow(Updater::FIRST_CHECK_MS - 1, true, false) == UpdateNews::NONE);
    CHECK(fixture.release.fetches == 0);

    // An automatic check finding nothing new says nothing.
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS) == UpdateNews::NONE);
    CHECK(updater->status().state == UpdateState::UP_TO_DATE);
    CHECK(fixture.release.fetches == 1);

    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS + Updater::CHECK_EVERY_MS - 1) == UpdateNews::NONE);
    CHECK(fixture.release.fetches == 1);
    (void)follow_until_settled(*updater, Updater::FIRST_CHECK_MS + Updater::CHECK_EVERY_MS);
    CHECK(fixture.release.fetches == 2);
}

TEST_CASE("with checking off nothing is fetched until the player asks", "[app]") {
    Fixture fixture;
    fixture.release.offer("0.2.0", true);
    const auto updater = fixture.updater();
    CHECK(follow_until_settled(*updater, Updater::CHECK_EVERY_MS * 3, false) == UpdateNews::NONE);
    CHECK(fixture.release.fetches == 0);

    updater->check_now();
    CHECK(follow_until_settled(*updater, Updater::CHECK_EVERY_MS * 3, false) == UpdateNews::UP_TO_DATE);
    CHECK(fixture.release.fetches == 1);
}

TEST_CASE("a newer version is offered, then downloaded and checked on the player's word, to install as the app ends",
          "[app]") {
    Fixture fixture;
    fixture.release.offer("0.3.0", true);
    const auto updater = fixture.updater();
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS) == UpdateNews::FOUND);
    auto status = updater->status();
    CHECK(status.state == UpdateState::AVAILABLE);
    CHECK(status.version == "0.3.0");
    CHECK(status.size == NEW_APPIMAGE.size());
    CHECK(status.can_install);
    CHECK_FALSE(status.when_quitting);
    // Nothing is installed before it's downloaded.
    REQUIRE(updater->install_at_exit().has_value());

    // An old download in the folder goes before the new one comes.
    std::filesystem::create_directories(fixture.temp.root() / "Updates");
    std::ofstream(fixture.temp.root() / "Updates" / "BaitAndTackle-old.part") << "stale";
    updater->download();
    CHECK(updater->status().state == UpdateState::DOWNLOADING);
    CHECK(updater->status().when_quitting);
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS) == UpdateNews::DOWNLOADED);
    CHECK(updater->status().state == UpdateState::READY);
    CHECK_FALSE(std::filesystem::exists(fixture.temp.root() / "Updates" / "BaitAndTackle-old.part"));
    // Ready, it isn't checked again.
    (void)follow_until_settled(*updater, Updater::FIRST_CHECK_MS + Updater::CHECK_EVERY_MS);
    CHECK(fixture.release.fetches == 2);

    CHECK(contents(fixture.image) == "the old AppImage");
    updater->install_when_quitting(false);
    CHECK_FALSE(updater->status().restart);
    REQUIRE(updater->install_at_exit().has_value());
    CHECK(contents(fixture.image) == NEW_APPIMAGE);
}

TEST_CASE("installing automatically downloads what an automatic check found, to install as the app ends", "[app]") {
    Fixture fixture;
    fixture.release.offer("0.3.0", true);
    const auto updater = fixture.updater();
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS, true, true) == UpdateNews::DOWNLOADED);
    CHECK(updater->status().state == UpdateState::READY);
    CHECK(updater->status().when_quitting);
    REQUIRE(updater->install_at_exit().has_value());
    CHECK(contents(fixture.image) == NEW_APPIMAGE);
}

TEST_CASE("a download that isn't what the manifest says is thrown away", "[app]") {
    Fixture fixture;
    fixture.release.offer("0.3.0", true, std::string(64, '0'));
    const auto updater = fixture.updater();
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS, true, true) == UpdateNews::FAILED);
    CHECK(updater->status().state == UpdateState::FAILED);
    CHECK(updater->status().problem.contains("thrown away"));
    CHECK(std::filesystem::is_empty(fixture.temp.root() / "Updates"));
    REQUIRE(updater->install_at_exit().has_value());
    CHECK(contents(fixture.image) == "the old AppImage");
}

TEST_CASE("a copy that can't update itself, or a release without its download, is only told", "[app]") {
    Fixture fixture;
    fixture.release.offer("0.3.0", true);
    const auto unpacked = fixture.updater(InstallKind::NONE);
    CHECK(follow_until_settled(*unpacked, Updater::FIRST_CHECK_MS, true, true) == UpdateNews::FOUND);
    CHECK_FALSE(unpacked->status().can_install);
    unpacked->download();
    CHECK(unpacked->status().state == UpdateState::AVAILABLE);

    fixture.release.offer("0.3.0", false);
    const auto appimage = fixture.updater();
    CHECK(follow_until_settled(*appimage, Updater::FIRST_CHECK_MS, true, true) == UpdateNews::FOUND);
    CHECK_FALSE(appimage->status().can_install);
    CHECK(appimage->status().size == 0);
}

TEST_CASE("Not now passes over that version on the automatic checks, but not when the player asks", "[app]") {
    Fixture fixture;
    fixture.release.offer("0.3.0", true);
    const auto updater = fixture.updater();
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS) == UpdateNews::FOUND);
    updater->not_now();
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS + Updater::CHECK_EVERY_MS) == UpdateNews::NONE);
    CHECK(updater->status().state == UpdateState::AVAILABLE);
    updater->check_now();
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS + Updater::CHECK_EVERY_MS) == UpdateNews::FOUND);
    // A later version is offered again.
    fixture.release.offer("0.4.0", true);
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS + (2 * Updater::CHECK_EVERY_MS)) == UpdateNews::FOUND);
}

TEST_CASE("a check that can't reach the release says so only when the player asked", "[app]") {
    Fixture fixture;
    fixture.release.reachable = false;
    const auto updater = fixture.updater();
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS) == UpdateNews::NONE);
    CHECK(updater->status().state == UpdateState::FAILED);
    CHECK(updater->status().problem.contains("couldn't reach GitHub"));
    updater->check_now();
    // Asked again while it looks, it says what it finds.
    updater->check_now();
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS) == UpdateNews::FAILED);

    fixture.release.reachable = true;
    fixture.release.offer("0.3.0", true);
    updater->check_now();
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS) == UpdateNews::FOUND);
    fixture.release.reachable = false;
    updater->download();
    CHECK(follow_until_settled(*updater, Updater::FIRST_CHECK_MS) == UpdateNews::FAILED);
    CHECK(updater->status().problem.contains("couldn't download"));
}

TEST_CASE("a manifest that doesn't read is a check that failed", "[app]") {
    Fixture fixture;
    std::ofstream(fixture.release.folder / "bait-and-tackle-update.txt") << "nothing useful\n";
    const auto updater = fixture.updater();
    updater->check_now();
    CHECK(follow_until_settled(*updater, 0) == UpdateNews::FAILED);
}

TEST_CASE("curl fetches a file: URL, and says when it can't", "[app]") {
    const wh::testing::TempFolder temp("wh-curl");
    const std::filesystem::path source = temp.root() / "source.txt";
    std::ofstream(source, std::ios::binary) << "fetched";
    std::string url = "file://" + source.generic_string();
#ifdef _WIN32
    url = "file:///" + source.generic_string();
#endif
    const std::filesystem::path to = temp.root() / "fetched.txt";
    REQUIRE(wh::updates::curl_fetch(url, to, 10).has_value());
    CHECK(contents(to) == "fetched");
    const auto missing = wh::updates::curl_fetch(url + ".missing", temp.root() / "missing.txt", 10);
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error().contains("curl returned"));
}
