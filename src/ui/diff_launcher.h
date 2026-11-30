// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Opens the one diff window for every request, compares the two sides off the main loop and shows
// the result; Refresh compares again.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "core/diff_job.h"
#include "ui/background_task.h"
#include "ui/diff_window.h"
#include "ui/gtkx/signal.h"

namespace vermilion::ui {

// The status line while the two sides are read and compared (both panes are empty then).
inline constexpr std::string_view kDiffComparingMessage = "Comparing...";
// The status line when a comparison cannot start because what a side comes from is gone (Refresh
// after the document was closed); both panes are empty and the titles stay.
inline constexpr std::string_view kDiffGoneMessage =
    "Cannot compare again: the document was closed.";

// The time of day that the pane titles carry: "12:04:31".
using DiffClock = std::function<std::string()>;

// The time of day of `time` (borrowed) in its own time zone: the hour from 00 to 23, the minutes
// and the seconds, two digits each: "09:04:31", "21:05:09". A null `time` gives an empty text and
// logs nothing.
std::string time_of_day(GDateTime* time);

// time_of_day() of the local time now.
std::string local_time_text();

// A pane title: `label`, a space, then `time` in brackets: "On disk: main.cpp (12:04:31)".
std::string diff_title(std::string_view label, std::string_view time);

// The one diff window of the program and the comparisons shown in it (M2.6; plan section 2,
// "Owner"). Owned by the application, not by a main window, because `vermilion --diff` has no
// main window; a main window borrows it. Every request reuses the window while it is open. A
// comparison takes both sides on the main loop (the snapshot), then reads and compares them on
// a worker thread, one BackgroundScope per comparison at Normal priority, and fills the panes on
// the main loop. A new comparison (a new request, or Refresh) and closing the window cancel the
// one in progress: its result is never shown. Main loop only.
class DiffLauncher {
public:
    // One request for a comparison: the banner's Show diff, File > Compare with Disk, the recovery
    // question's Compare, or `vermilion --diff`.
    struct Request {
        // The main window (borrowed; may be null). The window opens transient for the parent of
        // the request that opens it, and is destroyed with it.
        GtkWindow* parent = nullptr;
        // The pane titles without their time: "On disk: main.cpp", "In the editor: main.cpp".
        std::string left_label;
        std::string right_label;
        // Called on the main loop at the start of every comparison of this request (the first,
        // and each Refresh): both sides afresh, or nothing when what a side comes from is gone (a
        // closed document). Empty counts as nothing. It must not call the launcher.
        std::function<std::optional<DiffRequest>()> take;
    };

    // No window until the first request. `app` (borrowed) must outlive the launcher. `clock`
    // gives the time for the titles at the start of each comparison; empty means
    // local_time_text().
    explicit DiffLauncher(GtkApplication* app, DiffClock clock = {});
    // Cancels the comparison in progress and destroys the window if it is open.
    ~DiffLauncher();

    DiffLauncher(const DiffLauncher&) = delete;
    DiffLauncher& operator=(const DiffLauncher&) = delete;

    // Starts a comparison for `request`, which becomes the current one. Opens the window if it is
    // not open (a DiffWindow over request.parent whose refresh starts a new comparison of the
    // current request), and shows it or brings it forward. Then starts a comparison: the one in
    // progress is cancelled, take() is called; when it gives nothing, the status line shows
    // kDiffGoneMessage with empty panes; otherwise both titles become diff_title() of their label
    // and the clock's time, the status line shows kDiffComparingMessage with empty panes, and the
    // worker reads both sides (read_sides), then, back on the main loop and out again, compares
    // them (compare_sides). The report is then shown in the view (DiffView::show), which fills the
    // panes in slices.
    void compare(Request request);

    // The window while it is open, else null (borrowed).
    DiffWindow* window() const { return window_.get(); }
    // True from the start of a comparison until its report is in both panes; false once it is
    // cancelled, when take() gave nothing, and while no window is open.
    bool busy() const { return busy_; }

private:
    // Creates the window over `parent` (may be null) and watches its "destroy".
    void open_window(GtkWindow* parent);
    // A new comparison of the current request (compare() and Refresh).
    void start();
    // On the main loop after the worker has read both sides: compares them on the worker.
    void on_read(DiffSnapshot snapshot);
    // On the main loop with the worker's report: shows it.
    void on_report(DiffReport report);
    // The window's "destroy" (Escape, the title bar's close button, its parent destroyed): lets
    // go of the window, the request and the comparison.
    void on_destroyed();

    GtkApplication* app_; // borrowed
    DiffClock clock_;
    std::unique_ptr<DiffWindow> window_;
    gtkx::SignalConnection window_destroy_;
    Request current_; // the request the window shows
    bool busy_ = false;
    // Declared last, so it goes first: no worker result arrives while the rest is torn down.
    std::unique_ptr<BackgroundScope> scope_;
};

} // namespace vermilion::ui
