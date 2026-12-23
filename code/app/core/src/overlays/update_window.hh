// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <wh/rmlui/page_values.hh>
#include <wh/rmlui/ui.hh>
#include <wh/ui/input.hh>
#include <wh/updates/updater.hh>

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>

namespace wh::app {

// The window over the menu that tells of a new version
// (pages/update-window.rml): one that is out, to download now, read about or
// leave; its download, which goes on without the window; and one downloaded,
// to install now or as the app ends. Its buttons but the one that puts it
// away ask for what the General section's do (update_asked). It opens on a
// menu alone, so a match, its loading and a lobby are never covered: the
// news waits for them to end.
class UpdateWindow {
public:
    explicit UpdateWindow(std::filesystem::path page_file);

    // The page's data model. Made once, before the page shows.
    [[nodiscard]] static std::expected<void, std::string> add_model(rmlui::UI& ui);

    // The updater has news: the window opens with it as soon as it may.
    void tell() { waiting_ = true; }

    // Every frame, with what the updater has and this build's `version`. It
    // may be open only while `on_menu`; it doesn't open over another dialog,
    // nor while the player types.
    void follow(rmlui::UI& ui, const updates::UpdateStatus& status, std::string_view version, bool on_menu);

    [[nodiscard]] bool shown() const { return shown_; }

    // Whether the window took `event`: Escape and a gamepad's B put it away.
    // None while it isn't shown.
    [[nodiscard]] bool apply_input(const ui::Event& event, rmlui::UI& ui);
    // Whether `action` was the window's own: its button that puts it away.
    [[nodiscard]] bool apply_action(std::string_view action, rmlui::UI& ui);

private:
    void open(rmlui::UI& ui, const updates::UpdateStatus& status, std::string_view version);
    void close(rmlui::UI& ui);
    void show(rmlui::UI& ui, const updates::UpdateStatus& status, std::string_view version);

    std::filesystem::path page_file_;
    bool shown_ = false;
    // There is news the window hasn't told.
    bool waiting_ = false;
    // What the window tells of.
    updates::UpdateStatus told_;
};

// What the window shows of `status`, a new version out, downloading or
// downloaded, for this build's `version`: `title` and `line`; `go`, the big
// button's word, and `go_action`, both empty without one; `whats_new`,
// whether there is a button to read what changed; `later`, the word of the
// button that puts the window away, and `later_hint`, the same for the foot.
[[nodiscard]] rmlui::PageValues update_window_values(const updates::UpdateStatus& status, std::string_view version);

}  // namespace wh::app
