// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/crash_report_page.hh>

#include <pages/settings_page.hh>

#include <wh/app/logging.hh>
#include <wh/crash/crash_watch.hh>
#include <wh/utils/utf8.hh>

#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <format>
#include <utility>

namespace wh::app {

namespace {

constexpr std::array<crash::ReportPart, 3> PARTS{{
    {.file = crash::CRASH_FILE_NAME, .what = "The crash file"},
    {.file = LAST_RUN_LOG_FILE_NAME, .what = "The last run's log"},
    {.file = LOG_FILE_NAME, .what = "This run's log"},
}};

constexpr std::array<std::pair<std::string_view, CrashAsked>, 3> ASKED{{
    {"crash:make", CrashAsked::MAKE},
    {"crash:report-page", CrashAsked::REPORT_PAGE},
    {"crash:show", CrashAsked::SHOW},
}};

}  // namespace

std::span<const crash::ReportPart> report_parts() { return PARTS; }

rmlui::PageValues crash_values(const CrashShown& shown) {
    rmlui::PageRows rows;
    rows.reserve(shown.found.size());
    for (const crash::FoundPart& part : shown.found) {
        rows.push_back({{"what", std::string(part.what)}, {"written", part.written}});
    }

    return {
        {"crash_parts", std::move(rows)},
        {"crash_any", !shown.found.empty()},
        {"crash_made", shown.made},
        {"crash_problem", shown.problem},
    };
}

void show_crash_report(rmlui::UI& ui, const CrashShown& shown) {
    for (const auto& [name, value] : crash_values(shown)) {
        if (const auto set = ui.set_value(SETTINGS_MODEL, name, value); !set) {
            spdlog::error("the General section can't show {}: {}", name, set.error());
        }
    }
}

std::string folder_url(const std::filesystem::path& folder) {
    // A Windows path's drive takes a third slash: file:///C:/Users.
    std::string path = utils::utf8_text(folder);
    std::ranges::replace(path, '\\', '/');
    std::string url = path.starts_with('/') ? "file://" : "file:///";
    for (const char each : path) {
        const bool plain = (each >= 'a' && each <= 'z') || (each >= 'A' && each <= 'Z') ||
                           (each >= '0' && each <= '9') || std::string_view("/-_.~:").contains(each);
        url += plain ? std::string(1, each) : std::format("%{:02X}", static_cast<unsigned char>(each));
    }

    return url;
}

std::optional<CrashAsked> crash_asked(std::string_view action) {
    for (const auto& [named, asked] : ASKED) {
        if (action == named) {
            return asked;
        }
    }

    return std::nullopt;
}

}  // namespace wh::app
