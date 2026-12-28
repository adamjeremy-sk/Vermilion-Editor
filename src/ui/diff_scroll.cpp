// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Keeps the two diff panes scrolled together: moves, changes that are not moves, new bounds.

#include "ui/diff_scroll.h"

#include <algorithm>
#include <cmath>

namespace vermilion::ui {

namespace {

constexpr double kNear = 1.0;

double within(GtkAdjustment* adjustment, double value) {
    const double end =
        gtk_adjustment_get_upper(adjustment) - gtk_adjustment_get_page_size(adjustment);
    return std::max(std::min(value, end), gtk_adjustment_get_lower(adjustment));
}

} // namespace

DiffScroll::DiffScroll(GtkWidget* left, GtkWidget* right) : view_{left, right} {
    for (int side = 0; side < 2; ++side) {
        auto* view = GTK_SCROLLABLE(view_[side]);
        connect(vertical_, side, gtk_scrollable_get_vadjustment(view));
        connect(horizontal_, side, gtk_scrollable_get_hadjustment(view));
    }
}

// `this` and `axis` are members of the link, which owns these connections and outlives them.
void DiffScroll::connect(Axis& axis, int side, GtkAdjustment* adjustment) {
    axis.adjustment[side] = adjustment;
    axis.value_changed[side] = gtkx::connect<void(GtkAdjustment*)>(
        adjustment, "value-changed", [this, &axis, side](GtkAdjustment*) { moved(axis, side); });
    axis.changed[side] = gtkx::connect<void(GtkAdjustment*)>(
        adjustment, "changed", [this, &axis, side](GtkAdjustment*) { bounds_changed(axis, side); });
}

void DiffScroll::forget() {
    vertical_.wanted = false;
    horizontal_.wanted = false;
}

void DiffScroll::moved(Axis& axis, int side) {
    if (setting_ || !mapped() || (axis.wanted && side != axis.leader && shows(axis, side))) {
        return;
    }
    axis.wanted = true;
    axis.leader = side;
    axis.value = gtk_adjustment_get_value(axis.adjustment[side]);
    set(axis, 1 - side);
}

void DiffScroll::bounds_changed(Axis& axis, int side) {
    // The one that moved last knows where it is: what it shows can have another value now, and it
    // tells that as a move.
    if (!setting_ && mapped() && axis.wanted && side != axis.leader && !shows(axis, side)) {
        set(axis, side);
    }
}

bool DiffScroll::mapped() const {
    return gtk_widget_get_mapped(view_[0]) != FALSE && gtk_widget_get_mapped(view_[1]) != FALSE;
}

bool DiffScroll::shows(const Axis& axis, int side) {
    GtkAdjustment* adjustment = axis.adjustment[side];
    return std::fabs(gtk_adjustment_get_value(adjustment) - within(adjustment, axis.value)) < kNear;
}

void DiffScroll::set(const Axis& axis, int side) {
    setting_ = true;
    gtk_adjustment_set_value(axis.adjustment[side], within(axis.adjustment[side], axis.value));
    setting_ = false;
}

} // namespace vermilion::ui
