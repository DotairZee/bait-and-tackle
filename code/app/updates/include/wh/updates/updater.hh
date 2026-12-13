// SPDX-License-Identifier: GPL-3.0-or-later
// Looking for a new Bait & Tackle, downloading it and installing it as the
// app ends. The release's bait-and-tackle-update.txt (manifest.hh) is
// fetched when the app has run a little while and every six hours after,
// while the player keeps checking on, and whenever the player asks. A newer
// version is offered; with installing automatically on it is downloaded
// without asking. The download is checked against its SHA-256 and kept in
// the Updates folder, and installed as the app ends (install.hh).
// The checks and the downloads run on threads of their own, which the app
// follows each moment and doesn't wait for as it quits.
#pragma once

#include <wh/updates/install.hh>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace wh::updates {

// Where the newest release's downloads are, its manifest among them, and its
// page, where the player reads what changed and downloads by hand.
inline constexpr std::string_view RELEASE_DOWNLOADS =
    "https://github.com/DotairZee/bait-and-tackle/releases/download/nightly/";
inline constexpr std::string_view RELEASE_PAGE = "https://github.com/DotairZee/bait-and-tackle/releases/tag/nightly";

// Fetches `url` into the file `to`, giving up after `seconds`.
using Fetch = std::function<std::expected<void, std::string>(const std::string& url, const std::filesystem::path& to,
                                                             int seconds)>;

// The system's curl, which every Windows 10 and later, every Mac and most
// Linux systems have, fetching over HTTPS.
[[nodiscard]] std::expected<void, std::string> curl_fetch(const std::string& url, const std::filesystem::path& to,
                                                          int seconds);

enum class UpdateState : std::uint8_t {
    // Not looked yet.
    IDLE,
    CHECKING,
    UP_TO_DATE,
    // A newer version is out.
    AVAILABLE,
    DOWNLOADING,
    // Downloaded and checked: it installs as the app ends.
    READY,
    // The check or the download went wrong: `problem` says how.
    FAILED,
};

// What a moment's following found, for the app to tell the player.
enum class UpdateNews : std::uint8_t {
    NONE,
    // A newer version is out (`version`).
    FOUND,
    // The newer version is downloaded.
    DOWNLOADED,
    // The player asked, and this is the newest.
    UP_TO_DATE,
    // The player asked, or a download ended, and it went wrong.
    FAILED,
};

struct UpdateStatus {
    UpdateState state = UpdateState::IDLE;
    // The newer version, once one is found.
    std::string version;
    // Its download's size in bytes, 0 when not known.
    std::uint64_t size = 0;
    std::string problem;
    // Whether this copy installs updates itself, and the release has a
    // download for it.
    bool can_install = false;
    // Whether it is installed as the app ends, and whether the app starts
    // again after.
    bool when_quitting = false;
    bool restart = false;

    bool operator==(const UpdateStatus&) const = default;
};

struct UpdaterOptions {
    // This build's version, MAJOR.MINOR.PATCH.
    std::string version;
    // The release's folder of downloads, ending in a slash.
    std::string base_url;
    // Where downloads are kept until they are installed.
    std::filesystem::path folder;
    Install install;
    Fetch fetch = curl_fetch;
};

class Updater {
public:
    // The first check waits this long after the app starts, so it doesn't
    // slow the start; then one every six hours.
    static constexpr std::uint64_t FIRST_CHECK_MS = 20'000;
    static constexpr std::uint64_t CHECK_EVERY_MS = 6ULL * 60 * 60 * 1000;
    static constexpr int MANIFEST_SECONDS = 30;
    static constexpr int DOWNLOAD_SECONDS = 1800;
    static constexpr std::string_view MANIFEST = "bait-and-tackle-update.txt";

    explicit Updater(UpdaterOptions options);
    ~Updater();

    Updater(const Updater&) = delete;
    Updater(Updater&&) = delete;
    Updater& operator=(const Updater&) = delete;
    Updater& operator=(Updater&&) = delete;

    // Each moment, `now_ms` since the app started: checks when one is due
    // and `checking` is on, takes a check's or a download's result, and with
    // `automatic` downloads a newer version an automatic check found. What it
    // found for the player.
    [[nodiscard]] UpdateNews follow(std::uint64_t now_ms, bool checking, bool automatic);

    // Looks now, because the player asked.
    void check_now();
    // Downloads the newer version found, to install as the app ends.
    void download();
    // Not this version, this run: an automatic check passes over it.
    void not_now();
    // Installs the download as the app ends, and starts the app again after
    // it with `restart`: the player quits now to install it.
    void install_when_quitting(bool restart);

    [[nodiscard]] UpdateStatus status() const;

    // As the app ends: installs the download if it should be. Nothing to
    // install is no failure.
    [[nodiscard]] std::expected<void, std::string> install_at_exit();

private:
    // A thread's work and its answer, shared with the thread.
    struct CheckJob;
    struct DownloadJob;

    void start_check(bool asked);

    UpdaterOptions options_;
    UpdateStatus status_;
    std::string sha256_;
    std::filesystem::path download_;
    std::optional<std::uint64_t> last_check_ms_;
    bool asked_ = false;
    std::string passed_over_;
    std::shared_ptr<CheckJob> check_;
    std::shared_ptr<DownloadJob> fetching_;
};

}  // namespace wh::updates
