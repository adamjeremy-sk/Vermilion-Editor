// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Short ways are gone row by row, so that what is guessed is put right on the way; far ones are
// jumps.

#include "ui/row_scroll.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vermilion::ui {

namespace {

constexpr double kFar = 3; // pages

} // namespace

RowScroll::~RowScroll() {
    drop_adjustments();
}

void RowScroll::set_text(OwnText& text, TextLayout& layout) {
    text_ = &text;
    layout_ = &layout;
    changing_ = text.listen([this](int at, int removed, int added) { follow(at, removed, added); });
}

void RowScroll::drop(Bar& bar) {
    if (bar.adjustment) {
        g_signal_handler_disconnect(bar.adjustment.get(), bar.changed);
        bar.adjustment = {};
    }
}

void RowScroll::drop_adjustments() {
    drop(down_);
    drop(across_);
}

void RowScroll::set_adjustment(GtkOrientation orientation, GtkAdjustment* adjustment) {
    const bool down = orientation == GTK_ORIENTATION_VERTICAL;
    Bar& bar = down ? down_ : across_;
    drop(bar);
    bar.adjustment =
        adjustment != nullptr
            ? gtkx::ObjectPtr<GtkAdjustment>::ref(adjustment)
            : gtkx::ObjectPtr<GtkAdjustment>::adopt_floating(gtk_adjustment_new(0, 0, 0, 0, 0, 0));
    bar.changed =
        g_signal_connect(bar.adjustment.get(), "value-changed",
                         down ? G_CALLBACK(down_changed) : G_CALLBACK(across_changed), this);
    gtk_widget_queue_allocate(view_);
}

GtkAdjustment* RowScroll::adjustment(GtkOrientation orientation) const {
    return (orientation == GTK_ORIENTATION_VERTICAL ? down_ : across_).adjustment.get();
}

double RowScroll::page() const {
    return std::max(1, gtk_widget_get_height(view_));
}

int RowScroll::whole_rows() const {
    return std::max(1, static_cast<int>(std::floor(page() / height_)));
}

double RowScroll::left() const {
    return beside_ + kEdge -
           (across_.adjustment ? std::round(gtk_adjustment_get_value(across_.adjustment.get()))
                               : 0);
}

double RowScroll::room() const {
    return std::max(0.0, gtk_widget_get_width(view_) - beside_ - 2 * kEdge);
}

std::int64_t RowScroll::rows_above(TextLayout::Row row) {
    return layout_->rows_above(row.line) + row.row;
}

double RowScroll::value() {
    return static_cast<double>(rows_above(top_)) * height_ + rest_;
}

// Told before the edit is made: the text is not asked for anything.
void RowScroll::follow(int at, int removed, int added) {
    if (at < place_) {
        place_ = at + removed <= place_ ? place_ + added - removed : at;
    }
    find_again_ = true;
}

void RowScroll::rows_changed() {
    find_again_ = true;
    gtk_widget_queue_allocate(view_);
}

void RowScroll::find_top() {
    if (std::exchange(find_again_, false)) {
        top_ = layout_->row_of(place_);
    }
}

void RowScroll::keep_place() {
    place_ = text_->line_start(top_.line) + layout_->line(top_.line)->row_start(top_.row);
}

TextLayout::Row RowScroll::top() {
    find_top();
    return top_;
}

// So many pixels down, or up when below 0.
void RowScroll::walk(double distance) {
    const double to = rest_ + distance;
    const auto rows = static_cast<int>(std::floor(to / height_));
    const TextLayout::Row from = top_;
    top_ = layout_->moved(from, rows);
    const bool all = rows_above(top_) - rows_above(from) == rows;
    rest_ = all ? to - rows * height_ : 0; // 0 at the text's ends
}

// Measures what will be in view, and sees that no room is left below the last row.
void RowScroll::settle() {
    find_top();
    top_ = layout_->moved(top_, 0); // its line may have fewer rows now
    const int whole = whole_rows();
    const TextLayout::Row below = layout_->moved(top_, whole);
    if (rows_above(below) - rows_above(top_) < whole) {
        top_ = layout_->moved(below, 1 - whole);
        rest_ = 0;
    }
    keep_place();
}

void RowScroll::tell() {
    telling_ = true;
    if (down_.adjustment) {
        // At the end the last row stands below whole ones too.
        const auto most =
            static_cast<double>(std::max<std::int64_t>(0, layout_->rows() - whole_rows()));
        gtk_adjustment_configure(down_.adjustment.get(), value(), 0, most * height_ + page(),
                                 height_, page() * 0.9, page());
    }
    if (across_.adjustment) {
        const double width = std::max(1, gtk_widget_get_width(view_) - beside_);
        const double widest = layout_->room().wrap ? 0 : layout_->widest() + 2 * kEdge;
        const double upper = std::max(width, widest);
        const double value =
            std::clamp(gtk_adjustment_get_value(across_.adjustment.get()), 0.0, upper - width);
        gtk_adjustment_configure(across_.adjustment.get(), value, 0, upper, width * 0.1,
                                 width * 0.9, width);
    }
    telling_ = false;
}

void RowScroll::allocate() {
    settle();
    tell();
    // Who hears of the new bounds may set another value at once, as the link of two views does.
    if (down_.adjustment && gtk_adjustment_get_value(down_.adjustment.get()) != value()) {
        down_changed(down_.adjustment.get(), this);
        settle();
        tell();
    }
}

void RowScroll::down_changed(GtkAdjustment* down, gpointer scroll) {
    RowScroll& self = *static_cast<RowScroll*>(scroll);
    if (self.telling_ || self.layout_ == nullptr) {
        return;
    }
    self.find_top();
    const double value = gtk_adjustment_get_value(down);
    const double distance = value - self.value();
    if (std::abs(distance) <= kFar * self.page()) {
        self.walk(distance);
    } else {
        const double row = std::floor(value / self.height_);
        self.top_ = self.layout_->at(static_cast<std::int64_t>(row));
        self.rest_ = value - row * self.height_;
    }
    self.keep_place();
    gtk_widget_queue_allocate(self.view_);
}

void RowScroll::across_changed(GtkAdjustment* /*across*/, gpointer scroll) {
    const RowScroll& self = *static_cast<RowScroll*>(scroll);
    if (!self.telling_) {
        gtk_widget_queue_draw(self.view_);
    }
}

void RowScroll::put_at_top(TextLayout::Row row) {
    top_ = layout_->moved(row, 0);
    rest_ = 0;
    find_again_ = false;
    keep_place();
    gtk_widget_queue_allocate(view_);
}

void RowScroll::bring_into_view(int place) {
    find_top();
    const TextLayout::Row row = layout_->row_of(place);
    const int whole = whole_rows();
    const TextLayout::Row last = layout_->moved(top_, whole - 1);
    const auto before = [](TextLayout::Row a, TextLayout::Row b) {
        return a.line < b.line || (a.line == b.line && a.row < b.row);
    };
    if (before(row, top_)) {
        put_at_top(row);
    } else if (before(last, row)) {
        put_at_top(layout_->moved(row, 1 - whole));
    }
    if (GtkAdjustment* across = across_.adjustment.get();
        across != nullptr && !layout_->room().wrap) {
        const double x = layout_->x_of(place);
        gtk_adjustment_set_upper(across, std::max(gtk_adjustment_get_upper(across), x + 2 * kEdge));
        gtk_adjustment_clamp_page(across, x, x + 2 * kEdge);
    }
}

} // namespace vermilion::ui
