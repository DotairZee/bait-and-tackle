// SPDX-License-Identifier: GPL-3.0-or-later
// The problem report a player sends (owner, 2026-12-16 and 2026-12-22, as
// Zeetures' Help > Report a crash), after a crash or for anything else that
// went wrong: the crash file, if there is one, and the logs, zipped with an
// about.txt onto the Desktop, and the GitHub page a new issue is opened on,
// its form saying to drag the zip in. Nothing is sent by the game itself.
#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace wh::crash {

// Where a player opens a new issue.
inline constexpr std::string_view ISSUE_PAGE = "https://github.com/DotairZee/bait-and-tackle/issues/new";

// The issue form it opens, by its file's name in .github/ISSUE_TEMPLATE, and
// the ids of the form's fields the link fills in: a form's fields are named
// in the link by their ids (GitHub's "Syntax for GitHub's form schema").
inline constexpr std::string_view PROBLEM_FORM = "1-problem.yml";
inline constexpr std::string_view VERSION_FIELD = "version";
inline constexpr std::string_view REPORT_FIELD = "report";

// A file a report holds, in the user folder, and what it is in the player's
// words.
struct ReportPart {
    std::string_view file;
    std::string_view what;
};

// A date and time on this computer's clock.
struct LocalTime {
    std::int32_t year = 0;
    std::int32_t month = 1;  // 1..12
    std::int32_t day = 1;
    std::int32_t hour = 0;
    std::int32_t minute = 0;
    std::int32_t second = 0;
};

// Now, on this computer's clock.
[[nodiscard]] LocalTime local_now();

// "16 December 2026, 22:18".
[[nodiscard]] std::string date_text(const LocalTime& time);

// A part the user folder has, and when it was last written.
struct FoundPart {
    std::filesystem::path file;
    std::string_view what;
    std::string written;
};

// The parts `folder` has, in `parts`' order.
[[nodiscard]] std::vector<FoundPart> found_parts(const std::filesystem::path& folder,
                                                 std::span<const ReportPart> parts);

struct ReportOptions {
    // The user folder, which has the parts.
    std::filesystem::path folder;
    std::span<const ReportPart> parts;
    // The program, its version and the system: about.txt's first line.
    std::string about;
    // Where the zip goes: the Desktop.
    std::filesystem::path out_folder;
    LocalTime now;
};

// The report's zip, named for `now`, or why it couldn't be made: there is
// nothing to put in it, or it couldn't be written.
[[nodiscard]] std::expected<std::filesystem::path, std::string> make_report(const ReportOptions& options);

// The new issue's page, on the problem form: its version filled in with
// `about`, and its report with the zip named `report` to drag in. The form
// asks for a report itself when `report` is empty.
[[nodiscard]] std::string issue_url(std::string_view report, std::string_view about);

}  // namespace wh::crash
