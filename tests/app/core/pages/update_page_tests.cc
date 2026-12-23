// SPDX-License-Identifier: GPL-3.0-or-later
#include <pages/update_page.hh>

#include <wh/rmlui/page_values.hh>
#include <wh/updates/updater.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstdint>
#include <string>
#include <utility>

using wh::app::download_size;
using wh::app::update_action;
using wh::app::update_asked;
using wh::app::update_automatic_chosen;
using wh::app::update_check_chosen;
using wh::app::update_values;
using wh::app::UpdateAsked;
using wh::rmlui::PageValue;
using wh::rmlui::PageValues;
using wh::updates::UpdateState;
using wh::updates::UpdateStatus;

TEST_CASE("before the first check the General section offers to check, with this build's version", "[app]") {
    CHECK(update_values({}, "0.2.0") == PageValues{{"this_version", std::string("0.2.0")},
                                                   {"update_line", std::string()},
                                                   {"update_button", std::string("CHECK")},
                                                   {"update_action", std::string("settings:update:check")},
                                                   {"update_news", false}});
}

namespace {

UpdateStatus status_of(UpdateState state, std::string version = {}, std::uint64_t size = 0, bool can_install = false,
                       std::string problem = {}) {
    UpdateStatus status;
    status.state = state;
    status.version = std::move(version);
    status.size = size;
    status.can_install = can_install;
    status.problem = std::move(problem);
    return status;
}

}  // namespace

TEST_CASE("the General section's line and button follow what the updater found", "[app]") {
    const auto shows = [](const UpdateStatus& status) {
        const PageValues values = update_values(status, "0.2.0");
        return std::pair(std::get<std::string>(values.at("update_line")),
                         std::get<std::string>(values.at("update_action")));
    };
    const auto button = [](const UpdateStatus& status) {
        return std::get<std::string>(update_values(status, "0.2.0").at("update_button"));
    };
    const auto news = [](const UpdateStatus& status) { return update_values(status, "0.2.0").at("update_news"); };

    const UpdateStatus checking = status_of(UpdateState::CHECKING);
    CHECK(shows(checking) == std::pair(std::string("Looking for a new version"), std::string()));
    CHECK(news(checking) == PageValue{false});

    CHECK(shows(status_of(UpdateState::UP_TO_DATE)) ==
          std::pair(std::string("This is the newest version"), std::string("settings:update:check")));

    const UpdateStatus out = status_of(UpdateState::AVAILABLE, "0.3.0", 31'400'000, true);
    CHECK(shows(out) ==
          std::pair(std::string("Version 0.3.0 is out (31.4 MB)"), std::string("settings:update:download")));
    CHECK(button(out) == "UPDATE");
    CHECK(news(out) == PageValue{true});

    const UpdateStatus unpacked = status_of(UpdateState::AVAILABLE, "0.3.0");
    CHECK(shows(unpacked) == std::pair(std::string("Version 0.3.0 is out: download it from its page"),
                                       std::string("settings:update:release-page")));

    const UpdateStatus downloading = status_of(UpdateState::DOWNLOADING, "0.3.0");
    CHECK(shows(downloading) == std::pair(std::string("Downloading version 0.3.0"), std::string()));
    CHECK(news(downloading) == PageValue{true});

    const UpdateStatus ready = status_of(UpdateState::READY, "0.3.0");
    CHECK(shows(ready) ==
          std::pair(std::string("Version 0.3.0 installs as you quit"), std::string("settings:update:restart")));
    CHECK(button(ready) == "RESTART");

    const UpdateStatus failed = status_of(UpdateState::FAILED, {}, 0, false, "It went wrong.");
    CHECK(shows(failed) == std::pair(std::string("It went wrong."), std::string("settings:update:check")));
    CHECK(button(failed) == "TRY AGAIN");
}

TEST_CASE("a download's size is in megabytes, to a tenth", "[app]") {
    CHECK(download_size(0) == "0.0 MB");
    CHECK(download_size(31'449'999) == "31.4 MB");
    CHECK(download_size(1'250'000) == "1.2 MB");
}

TEST_CASE("the General section's update steppers and buttons ask for what they say", "[app]") {
    CHECK(update_check_chosen("settings:update-check:on") == true);
    CHECK(update_check_chosen("settings:update-check:off") == false);
    CHECK(update_automatic_chosen("settings:update-automatic:on") == true);
    CHECK(update_automatic_chosen("settings:update-automatic:off") == false);
    CHECK(update_asked("settings:update:check") == UpdateAsked::CHECK);
    CHECK(update_asked("settings:update:download") == UpdateAsked::DOWNLOAD);
    CHECK(update_asked("settings:update:restart") == UpdateAsked::RESTART);
    CHECK(update_asked("settings:update:release-page") == UpdateAsked::RELEASE_PAGE);

    for (const UpdateAsked asked :
         {UpdateAsked::CHECK, UpdateAsked::DOWNLOAD, UpdateAsked::RESTART, UpdateAsked::RELEASE_PAGE}) {
        CHECK(update_asked(update_action(asked)) == asked);
    }

    const char* other =
        GENERATE("settings:update-check:", "settings:update-check:ON", "settings:update-automatic",
                 "settings:update:", "settings:update:check-now", "settings:sound-in-background:on", "");
    CAPTURE(other);
    CHECK_FALSE(update_check_chosen(other).has_value());
    CHECK_FALSE(update_automatic_chosen(other).has_value());
    CHECK_FALSE(update_asked(other).has_value());
}
