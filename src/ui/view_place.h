// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Where the person is in a text: the cursor and the first row in view, kept over a reload.

#pragma once

#include <gtk/gtk.h>

#include <optional>

#include "ui/gtkx/async_guard.h"
#include "ui/gtkx/object_ptr.h"
#include "ui/gtkx/signal.h"

namespace vermilion::ui {

// A place in a text is a line and a character, never a height in pixels: GTK gives the lines of a
// new text their heights little by little, and a height that it has not come to yet is cut off.
struct ViewPosition {
    int line = 0;         // 0-based line of the cursor
    int line_offset = 0;  // 0-based character offset of the cursor in its line
    int top_line = 0;     // the line of the first row that is whole in the view
    int top_offset = 0;   // and the row's first character in that line
    int above = 0;        // how many pixels of the view are above that row
    bool centred = false; // typewriter mode holds the cursor's line in the middle
};

// Puts a position back after the text was replaced, and remembers it until the person moves: a file
// that is written all the time is loaded again before GTK has come to the place, and one that is
// written slowly is short for a moment.
class ViewPlace {
public:
    // Both are borrowed and must outlive this object; the view is the scrolled window's child.
    ViewPlace(GtkTextView* view, GtkScrolledWindow* scrolled);

    ViewPlace(const ViewPlace&) = delete;
    ViewPlace& operator=(const ViewPlace&) = delete;

    // The position now; the one that was put back last, while the person has not moved since.
    // `centred` is the caller's.
    ViewPosition position() const;

    // The cursor goes back, clamped to the text; the view goes back to its first row unless
    // `scroll` is false.
    void put_back(const ViewPosition& position, bool scroll);

    // The person has moved: what was put back is no longer where they are. For a cursor that moves
    // or a text that changes without a key or a button in the view (Find, a choice in Compare).
    void let_go();

    // put_back() is moving the cursor itself.
    bool moving() const { return moving_; }

private:
    int row_top(const GtkTextIter& row) const;
    bool measured() const;
    void go(int tries);
    void hold();

    GtkTextView* view_;
    gtkx::ObjectPtr<GtkAdjustment> scroll_;
    std::optional<ViewPosition> wanted_; // put back, and the person has not moved since
    bool holding_ = false;               // the view too, not the cursor alone
    bool moving_ = false;
    int tries_ = 0; // how often GTK may still be asked to go there
    gtkx::SignalConnection acted_;
    gtkx::SignalConnection scrolled_;
    gtkx::SignalConnection grown_;
    gtkx::AsyncGuard<ViewPlace> guard_{this}; // last member: it goes first
};

// Brings the cursor into view, some way from the edges, after a command moved it: the one way for
// Find, Replace, the next misspelt word, a merge and the edits by command. ViewPlace and typewriter
// scrolling follow the cursor themselves and have the last word where they are on.
void show_cursor(GtkTextView* view);

} // namespace vermilion::ui
