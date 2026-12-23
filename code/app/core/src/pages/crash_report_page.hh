// SPDX-License-Identifier: GPL-3.0-or-later
// The General section's problem report (pages/settings-general.rml), for a
// crash or anything else that went wrong: what a report would hold, Make,
// which zips it onto the Desktop, Open, which opens a new issue on GitHub to
// drag it into, and Show, which opens the folder the report was made in
// (wh::crash).
#pragma once

#include <wh/crash/crash_report.hh>
#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/ui.hh>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace wh::app {

// What a report holds, in the user folder: the crash file, the last run's
// log, and this run's.
[[nodiscard]] std::span<const crash::ReportPart> report_parts();

// What the section's buttons ask for.
enum class CrashAsked : std::uint8_t {
    // Zip the parts onto the Desktop.
    MAKE,
    // Open a new issue on GitHub, its form saying to drag the zip in.
    REPORT_PAGE,
    // Open the folder the report was made in.
    SHOW,
};

struct CrashShown {
    std::span<const crash::FoundPart> found;
    // The report made, its file's name; empty before one is.
    std::string made;
    // Why the last report wasn't made; empty when it was.
    std::string problem;
};

// The section's values: `crash_parts`, a row a part the folder has with its
// `what` and `written`; `crash_any`, whether there is one; `crash_made`, the
// report made; `crash_problem`, why it wasn't.
[[nodiscard]] rmlui::PageValues crash_values(const CrashShown& shown);

// The section shows `shown`.
void show_crash_report(rmlui::UI& ui, const CrashShown& shown);

// The file: URL that opens `folder` in the system's file manager.
[[nodiscard]] std::string folder_url(const std::filesystem::path& folder);

// What a button of the section asks for; none for any other action.
[[nodiscard]] std::optional<CrashAsked> crash_asked(std::string_view action);

}  // namespace wh::app
