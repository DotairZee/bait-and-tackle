// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/crash_report_page.hh>

#include <wh/app/logging.hh>
#include <wh/crash/crash_report.hh>
#include <wh/crash/crash_watch.hh>
#include <wh/rmlui/page_values.hh>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>
#include <vector>

using wh::app::crash_asked;
using wh::app::crash_values;
using wh::app::CrashAsked;
using wh::app::folder_url;
using wh::app::report_parts;
using wh::rmlui::PageRows;
using wh::rmlui::PageValues;

TEST_CASE("a problem report holds the crash file, the last run's log and this run's, in that order", "[app]") {
    const auto parts = report_parts();
    REQUIRE(parts.size() == 3);
    CHECK(parts[0].file == wh::crash::CRASH_FILE_NAME);
    CHECK(parts[1].file == wh::app::LAST_RUN_LOG_FILE_NAME);
    CHECK(parts[2].file == wh::app::LOG_FILE_NAME);
}

TEST_CASE("with nothing found, the General section has nothing to send", "[app]") {
    CHECK(crash_values({}) == PageValues{{"crash_parts", PageRows{}},
                                         {"crash_any", false},
                                         {"crash_made", std::string()},
                                         {"crash_problem", std::string()}});
}

TEST_CASE("the General section lists what a report holds, the report made and why one wasn't", "[app]") {
    const std::vector<wh::crash::FoundPart> found{
        {.file = "crash.txt", .what = "The crash file", .written = "16 December 2026, 22:18"}};
    CHECK(crash_values({.found = found, .made = "report.zip", .problem = "No room"}) ==
          PageValues{{"crash_parts", PageRows{{{"what", std::string("The crash file")},
                                               {"written", std::string("16 December 2026, 22:18")}}}},
                     {"crash_any", true},
                     {"crash_made", std::string("report.zip")},
                     {"crash_problem", std::string("No room")}});
}

TEST_CASE("the problem report's buttons are its actions alone", "[app]") {
    CHECK(crash_asked("crash:make") == CrashAsked::MAKE);
    CHECK(crash_asked("crash:report-page") == CrashAsked::REPORT_PAGE);
    CHECK(crash_asked("crash:show") == CrashAsked::SHOW);
    CHECK_FALSE(crash_asked("crash:").has_value());
    CHECK_FALSE(crash_asked("settings:update:check").has_value());
}

TEST_CASE("a folder opens by its file URL, what a URL can't hold written as bytes", "[app]") {
#ifdef _WIN32
    CHECK(folder_url(std::filesystem::path(L"C:\\Users\\Zee\\Desk top")) == "file:///C:/Users/Zee/Desk%20top");
#else
    CHECK(folder_url("/home/zee/Desk top & more") == "file:///home/zee/Desk%20top%20%26%20more");
#endif
}
