// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Where the person is in a text: the cursor and the first row in view, kept over a reload.

#pragma once

#include <gtk/gtk.h>

#include <optional>

#include "gtkx/signal.h"
#include "text/own_text.h"

namespace vermilion::ui {

// A place in a text is a line and a character of it, from 0.
struct ViewPosition {
    int line = 0; // of the cursor
    int line_offset = 0;
    int top_line = 0; // of the first row in view, where it begins
    int top_offset = 0;
    bool centred = false; // typewriter mode holds the cursor's row in the middle
};

// Puts a position back after the text was replaced, and remembers it until the person moves: a
// file that is written slowly is short for a moment, and loaded again when it is whole.
class ViewPlace {
public:
    // Both are borrowed: this object goes before them. The view is its scrolled window's child.
    ViewPlace(GtkWidget* view, OwnText& text);

    ViewPlace(const ViewPlace&) = delete;
    ViewPlace& operator=(const ViewPlace&) = delete;

    // The position now; the one that was put back last, while the person has not moved since.
    // `centred` is the caller's.
    ViewPosition position() const;
    // The cursor goes back, as near as the text allows; the view goes back to its first row unless
    // `scroll` is false.
    void put_back(const ViewPosition& position, bool scroll);
    // The person has moved: what was put back is no longer where they are. For a cursor that moves
    // or a text that changes without a key or a button in the view (Find, a choice in Compare).
    void let_go() { wanted_.reset(); }
    // put_back() is moving the cursor itself.
    bool moving() const { return moving_; }

private:
    GtkWidget* view_;
    OwnText& text_;
    std::optional<ViewPosition> wanted_; // put back, and the person has not moved since
    bool moving_ = false;
    gtkx::SignalConnection acted_;
};

} // namespace vermilion::ui
