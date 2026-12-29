// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The linked scrolling of the two diff panes: when one is scrolled, the other follows.

#pragma once

#include <gtk/gtk.h>

#include "gtkx/signal.h"

namespace vermilion::ui {

// Links the scrolling of two scrollable widgets, the left and the right pane of the diff view
// (M2.6, amendments A4 and A12). Each keeps its own adjustments (those of its scrolled window); the
// link never shares one, it sets values. Both panes have the same rows, folded alike and all of one
// height, so the same value is the same place, up and down as well as sideways. GTK keeps every
// value within its view's bounds, so a view that cannot go as far stops at its end, and the other
// keeps its value; the panes can go equally far (RowScroll::join_across()).
//
// The link keeps the value it wants on each axis: the one the user scrolled to last, taken from the
// view that moved last. Every value change of that view is a move. A value change of the other one,
// the one that follows, is a move too, unless that view already shows the wanted value (it is less
// than one pixel from it, or as near as its bounds allow). A move takes the value from the view
// that changed, which is then the view that moved last, and sets the other view to it. When the
// bounds of the view that follows change (a fold opened, a new size) and it no longer shows the
// value, it is set to it again. While the link sets a value it ignores every change reported, and
// while either view is not mapped it ignores every change too. Before the first move of an axis,
// and after forget(), the link wants no value on it, and any change is a move. Main loop only.
class DiffScroll {
public:
    // Links `left` and `right` (GtkScrollable, borrowed; each must already be the child of its
    // scrolled window and outlive the link, with the same adjustments). The link wants no value yet
    // and sets none.
    DiffScroll(GtkWidget* left, GtkWidget* right);
    // Disconnects from the adjustments (nothing is set).
    ~DiffScroll() = default;

    DiffScroll(const DiffScroll&) = delete;
    DiffScroll& operator=(const DiffScroll&) = delete;

    // Wants no value on either axis (for a new text): until the next move nothing follows, and a
    // change of bounds sets nothing.
    void forget();

private:
    // One direction of the link: the two adjustments (borrowed), the value it wants and the view
    // that moved last.
    struct Axis {
        GtkAdjustment* adjustment[2] = {nullptr, nullptr};
        gtkx::SignalConnection value_changed[2];
        gtkx::SignalConnection changed[2];
        bool wanted = false;
        int leader = 0; // the view that moved last: 0 left, 1 right
        double value = 0.0;
    };

    void connect(Axis& axis, int side, GtkAdjustment* adjustment);
    // "value-changed" of view `side` on `axis`: a move, or nothing (see above).
    void moved(Axis& axis, int side);
    // "changed" (the bounds) of view `side` on `axis`: sets it to the value again when needed.
    void bounds_changed(Axis& axis, int side);
    // True while both views are mapped (on the screen).
    bool mapped() const;
    // True when view `side` is less than one pixel from the value, or as near as it can go.
    static bool shows(const Axis& axis, int side);
    // Sets view `side` to the value of `axis`, ignoring the changes this reports.
    void set(const Axis& axis, int side);

    GtkWidget* view_[2]; // borrowed
    bool setting_ = false;
    // Declared last, so they are disconnected first.
    Axis vertical_;
    Axis horizontal_;
};

} // namespace vermilion::ui
