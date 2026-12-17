// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace wh::app {

// This run's log, and the last run's, in the user folder.
inline constexpr std::string_view LOG_FILE_NAME = "bait-and-tackle.log";
inline constexpr std::string_view LAST_RUN_LOG_FILE_NAME = "bait-and-tackle.1.log";

// spdlog's default logger writes to the console and to LOG_FILE_NAME in
// `folder`, the two runs before kept as bait-and-tackle.1.log and
// bait-and-tackle.2.log.
// Returns the log file, or why it couldn't be opened; the console then logs
// alone. So it does when a log of the runs before can't move up a place, as
// on Windows while another run still writes its log: every log then
// stays where it was.
[[nodiscard]] std::expected<std::filesystem::path, std::string> start_logging(const std::filesystem::path& folder);

}  // namespace wh::app
