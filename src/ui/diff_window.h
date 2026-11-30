// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The diff window: the bar with its Refresh button above the diff view, and the window's keys.

#pragma once

#include <gtk/gtk.h>

#include <functional>

#include "ui/diff_view.h"

namespace vermilion::ui {

// The diff window opens wide enough for two panes of this many columns (DiffView::text_width)...
inline constexpr int kDiffOpenColumns = 80;
// ...and high enough for this many lines in each pane (DiffView::text_height).
inline constexpr int kDiffOpenLines = 36;

// The separate, non-modal, read-only window that shows a diff (M2.6, design item 1), titled
// "Vermilion Editor Compare", with the classes "vm-main" (the classic look) and "vm-diff". Its
// child is a vertical box: the bar (a box of the class "vm-diff-bar" holding the Refresh button),
// then the diff view. Main loop only.
class DiffWindow {
public:
    // What the window needs from its owner.
    struct Host {
        // F5 or the Refresh button: compare the two sides again. May be empty.
        std::function<void()> refresh;
    };

    // Creates the window for `app`, hidden, with no menu bar. With a `parent` (borrowed; may be
    // null) the window is transient for it and destroyed with it. GTK owns the window; this
    // object must be destroyed when the window emits "destroy". Closing the window (Escape, or
    // the close button of the title bar) destroys it. The window's actions: "win.refresh" (F5 and
    // the Refresh button, tooltip "Compare again (F5)") calls refresh(); "win.close" (Escape)
    // calls close(). Their keys are set on `app` here. The window opens with the text area of
    // each pane exactly text_width(kDiffOpenColumns) wide and text_height(kDiffOpenLines) high,
    // and can be made smaller afterwards.
    DiffWindow(GtkApplication* app, GtkWindow* parent, Host host);

    DiffWindow(const DiffWindow&) = delete;
    DiffWindow& operator=(const DiffWindow&) = delete;

    GtkWindow* window() const { return window_; }
    DiffView& view() { return view_; }

    // Shows the window, or brings it forward.
    void present();

    // What "win.refresh" does: calls Host::refresh when it is set.
    void refresh();
    // What "win.close" does: destroys the window, as the close button of the title bar does.
    void close();

private:
    // The parts of the constructor, in the order it calls them: the actions and their keys; the
    // bar above the view; the opening size.
    void add_actions(GtkApplication* app);
    void assemble();
    void set_opening_size();

    GtkWindow* window_ = nullptr; // borrowed; GTK owns the window
    Host host_;
    DiffView view_;
};

} // namespace vermilion::ui
