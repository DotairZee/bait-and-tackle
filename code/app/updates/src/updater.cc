// SPDX-License-Identifier: GPL-3.0-or-later
#include <wh/updates/updater.hh>

#include <wh/sdl/files/programs.hh>
#include <wh/updates/manifest.hh>
#include <wh/updates/sha256.hh>
#include <wh/utils/utf8.hh>

#include <spdlog/spdlog.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>  // NOLINT(portability-restrict-system-includes): a check's or a download's thread, which nothing joins
#include <utility>

namespace wh::updates {

namespace {

// The start of every download's name: older ones are cleared out before a
// new one comes.
constexpr std::string_view DOWNLOAD_PREFIX = "BaitAndTackle";
constexpr std::string_view PART = ".part";
constexpr std::string_view UNREACHED = "Bait & Tackle couldn't reach GitHub to look for a new version.";

std::expected<std::string, std::string> file_text(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::unexpected(std::format("{} doesn't open", utils::utf8_text(path)));
    }
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

// Runs `work` on a thread of its own, into `job`; without a thread, at once.
template <typename Job, typename Work>
void run_detached(const std::shared_ptr<Job>& job, Work&& work) {
    const auto run = [job, task = std::forward<Work>(work)] {
        job->answer = task();
        job->done.store(true, std::memory_order_release);
    };
    try {
        std::thread(run).detach();
    } catch (const std::system_error&) {
        // The system has no thread to give.
        run();
    }
}

}  // namespace

struct Updater::CheckJob {
    std::expected<Manifest, std::string> answer = std::unexpected(std::string());
    std::atomic<bool> done = false;
};

struct Updater::DownloadJob {
    std::expected<std::filesystem::path, std::string> answer = std::unexpected(std::string());
    std::atomic<bool> done = false;
};

std::expected<void, std::string> curl_fetch(const std::string& url, const std::filesystem::path& to, int seconds) {
    std::error_code error;
    std::filesystem::remove(to, error);
    const std::array<std::string, 9> arguments{
        "curl", "-fsSL", "--max-time", std::to_string(seconds), "-A", "BaitAndTackle", "-o", utils::utf8_text(to), url};
    const auto returned = sdl::run_program(arguments);
    if (!returned) {
        return std::unexpected(returned.error());
    }
    if (*returned != 0 || !std::filesystem::exists(to, error)) {
        return std::unexpected(std::format("curl returned {} for {}", *returned, url));
    }
    return {};
}

Updater::Updater(UpdaterOptions options) : options_(std::move(options)) {}

Updater::~Updater() = default;

void Updater::start_check(bool asked) {
    asked_ = asked;
    status_.state = UpdateState::CHECKING;
    check_ = std::make_shared<CheckJob>();
    run_detached(check_,
                 [fetch = options_.fetch, url = options_.base_url + std::string(MANIFEST),
                  file = options_.folder / std::string(MANIFEST)]() -> std::expected<Manifest, std::string> {
                     std::error_code error;
                     std::filesystem::create_directories(file.parent_path(), error);
                     if (auto fetched = fetch(url, file, MANIFEST_SECONDS); !fetched) {
                         return std::unexpected(fetched.error());
                     }
                     auto text = file_text(file);
                     std::filesystem::remove(file, error);
                     if (!text) {
                         return std::unexpected(text.error());
                     }
                     return read_manifest(*text);
                 });
}

UpdateNews Updater::follow(std::uint64_t now_ms, bool checking, bool automatic) {
    UpdateNews news = UpdateNews::NONE;
    if (check_ && check_->done.load(std::memory_order_acquire)) {
        const std::expected<Manifest, std::string> answer = std::move(check_->answer);
        check_.reset();
        if (!answer) {
            spdlog::info("update check: no answer ({})", answer.error());
            status_.state = UpdateState::FAILED;
            status_.problem = UNREACHED;
            news = asked_ ? UpdateNews::FAILED : UpdateNews::NONE;
        } else if (!is_later(answer->version, options_.version)) {
            spdlog::info("update check: {} is the newest", options_.version);
            status_.state = UpdateState::UP_TO_DATE;
            news = asked_ ? UpdateNews::UP_TO_DATE : UpdateNews::NONE;
        } else {
            spdlog::info("update check: {} is out (this is {})", answer->version, options_.version);
            const std::optional<ManifestFile> file = answer->file(options_.install.file);
            status_.state = UpdateState::AVAILABLE;
            status_.version = answer->version;
            status_.size = file ? file->size : 0;
            status_.can_install = options_.install.kind != InstallKind::NONE && file.has_value();
            sha256_ = file ? file->sha256 : std::string();
            if (!asked_ && answer->version == passed_over_) {
                news = UpdateNews::NONE;
            } else if (!asked_ && automatic && status_.can_install) {
                download();
            } else {
                news = UpdateNews::FOUND;
            }
        }
    }
    if (fetching_ && fetching_->done.load(std::memory_order_acquire)) {
        const std::expected<std::filesystem::path, std::string> answer = std::move(fetching_->answer);
        fetching_.reset();
        if (answer) {
            spdlog::info("update: {} downloaded and checked ({})", status_.version, utils::utf8_text(*answer));
            status_.state = UpdateState::READY;
            download_ = *answer;
            news = UpdateNews::DOWNLOADED;
        } else {
            spdlog::warn("update: the download of {} failed: {}", status_.version, answer.error());
            status_.state = UpdateState::FAILED;
            status_.problem = answer.error();
            news = UpdateNews::FAILED;
        }
    }
    const bool busy = check_ || fetching_ || status_.state == UpdateState::READY;
    const bool due = now_ms >= FIRST_CHECK_MS && (!last_check_ms_ || now_ms - *last_check_ms_ >= CHECK_EVERY_MS);
    if (checking && !busy && due) {
        last_check_ms_ = now_ms;
        start_check(false);
    }
    return news;
}

void Updater::check_now() {
    if (check_) {
        asked_ = true;
        return;
    }
    if (fetching_ || status_.state == UpdateState::READY) {
        return;
    }
    start_check(true);
}

void Updater::download() {
    if (status_.state != UpdateState::AVAILABLE || !status_.can_install || fetching_) {
        return;
    }
    // Downloaded, it installs as the app ends: the player asked for it, or
    // installing automatically is on.
    status_.state = UpdateState::DOWNLOADING;
    status_.when_quitting = true;
    std::error_code error;
    std::filesystem::create_directories(options_.folder, error);
    for (auto entry = std::filesystem::directory_iterator(options_.folder, error);
         !error && entry != std::filesystem::directory_iterator(); entry.increment(error)) {
        if (utils::utf8_text(entry->path().filename()).starts_with(DOWNLOAD_PREFIX)) {
            std::error_code removing;
            std::filesystem::remove(entry->path(), removing);
        }
    }
    fetching_ = std::make_shared<DownloadJob>();
    run_detached(
        fetching_,
        [fetch = options_.fetch, url = options_.base_url + options_.install.file,
         done = options_.folder / options_.install.file,
         sha256 = sha256_]() -> std::expected<std::filesystem::path, std::string> {
            std::filesystem::path part = done;
            part += PART;
            if (auto fetched = fetch(url, part, DOWNLOAD_SECONDS); !fetched) {
                return std::unexpected("Bait & Tackle couldn't download the new version.");
            }
            const auto sum = sha256_of_file(part);
            std::error_code failure;
            if (!sum || *sum != sha256) {
                std::filesystem::remove(part, failure);
                return std::unexpected("The download wasn't what it should be, so it was thrown away.");
            }
            std::filesystem::rename(part, done, failure);
            if (failure) {
                return std::unexpected(std::format("{} isn't kept: {}", utils::utf8_text(done), failure.message()));
            }
            return done;
        });
}

void Updater::not_now() { passed_over_ = status_.version; }

void Updater::install_when_quitting(bool restart) {
    status_.when_quitting = true;
    status_.restart = restart;
}

UpdateStatus Updater::status() const { return status_; }

std::expected<void, std::string> Updater::install_at_exit() {
    if (status_.state != UpdateState::READY || !status_.when_quitting) {
        return {};
    }
    spdlog::info("update: installing {}{}", utils::utf8_text(download_),
                 status_.restart ? ", then starting again" : "");
    return install_update(options_.install, download_, options_.folder, status_.restart);
}

}  // namespace wh::updates
