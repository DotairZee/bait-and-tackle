// SPDX-License-Identifier: GPL-3.0-or-later
// The General section's updates (pages/settings-general.rml): whether the app
// looks for a new version and installs one by itself, and what the updater
// found, with the one thing to do about it.
#pragma once

#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/ui.hh>
#include <wh/updates/updater.hh>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace wh::app {

// What the General section's Update button and the update window's ask for.
enum class UpdateAsked : std::uint8_t {
    // Look for a new version now.
    CHECK,
    // Download the new version found.
    DOWNLOAD,
    // Install the download now: the app quits and starts again.
    RESTART,
    // Open the release's page, to read what changed or download by hand.
    RELEASE_PAGE,
};

// What the General section shows of the updater, for this build's
// `version`: `this_version`; `update_line`, a line on what was found, empty
// when there is nothing to say; `update_button`, the button's word, and
// `update_action`, its action, empty while it waits; and `update_news`,
// whether a newer version is out, which shows the row that opens its page.
[[nodiscard]] rmlui::PageValues update_values(const updates::UpdateStatus& status, std::string_view version);

// `bytes` as the General section says a download's size: "31.4 MB".
[[nodiscard]] std::string download_size(std::uint64_t bytes);

// The updater's status, for the General section.
void show_update(rmlui::UI& ui, const updates::UpdateStatus& status, std::string_view version);

// Whether the General section's steppers ask to look for updates, or to
// install them automatically; none for any other action.
[[nodiscard]] std::optional<bool> update_check_chosen(std::string_view action);
[[nodiscard]] std::optional<bool> update_automatic_chosen(std::string_view action);

// The action of a button that asks for `asked`, on the General section and in
// the update window (overlays/update_window.hh).
[[nodiscard]] std::string_view update_action(UpdateAsked asked);

// What such a button's action asks for; none for any other action.
[[nodiscard]] std::optional<UpdateAsked> update_asked(std::string_view action);

}  // namespace wh::app
