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
    if (beside_it_ != nullptr) {
        beside_it_->beside_it_ = nullptr;
    }
    drop_adjustments();
}

void RowScroll::join_across(RowScroll& one, RowScroll& other) {
    one.beside_it_ = &other;
    other.beside_it_ = &one;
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
    place_ = layout_->start_of(top_);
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
    if (centred_) {
        put_centre();
    }
    find_top();
    top_ = layout_->moved(top_, 0); // its line may have fewer rows now
    const int whole = least_rows();
    const TextLayout::Row below = layout_->moved(top_, whole);
    if (rows_above(below) - rows_above(top_) < whole) {
        top_ = layout_->moved(below, 1 - whole);
        rest_ = 0;
    }
    keep_place();
}

// How far to the right the text goes on beyond the view.
double RowScroll::reach() const {
    if (layout_ == nullptr || layout_->room().wrap) {
        return 0;
    }
    const double width = std::max(1, gtk_widget_get_width(view_) - beside_);
    return std::max(0.0, layout_->widest() + 2 * kEdge - width);
}

void RowScroll::tell_across() {
    if (!across_.adjustment) {
        return;
    }
    const bool was = std::exchange(telling_, true);
    const double width = std::max(1, gtk_widget_get_width(view_) - beside_);
    const double most = std::max(reach(), beside_it_ != nullptr ? beside_it_->reach() : 0);
    const double value = std::clamp(gtk_adjustment_get_value(across_.adjustment.get()), 0.0, most);
    gtk_adjustment_configure(across_.adjustment.get(), value, 0, most + width, width * 0.1,
                             width * 0.9, width);
    telling_ = was;
}

void RowScroll::tell() {
    telling_ = true;
    if (down_.adjustment) {
        // At the end the last row stands below whole ones too.
        const auto most =
            static_cast<double>(std::max<std::int64_t>(0, layout_->rows() - least_rows()));
        gtk_adjustment_configure(down_.adjustment.get(), value(), 0, most * height_ + page(),
                                 height_, page() * 0.9, page());
    }
    telling_ = false;
    tell_across();
    if (beside_it_ != nullptr) {
        beside_it_->tell_across();
    }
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
    self.centred_ = false;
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

int RowScroll::least_rows() const {
    const int whole = whole_rows();
    return space_below_ ? whole / 2 + 1 : whole;
}

void RowScroll::set_space_below(bool on) {
    if (on != space_below_) {
        space_below_ = on;
        gtk_widget_queue_allocate(view_);
    }
}

void RowScroll::put_centre() {
    top_ = layout_->moved(layout_->row_of(text_->selection().cursor), -(whole_rows() / 2));
    rest_ = 0;
    find_again_ = false;
    keep_place();
}

void RowScroll::centre_cursor() {
    centred_ = true;
    put_centre();
    bring_across(text_->selection().cursor, text_->selection().cursor);
    gtk_widget_queue_allocate(view_);
}

void RowScroll::put_at_top(TextLayout::Row row) {
    centred_ = false;
    top_ = layout_->moved(row, 0);
    rest_ = 0;
    find_again_ = false;
    keep_place();
    gtk_widget_queue_allocate(view_);
}

void RowScroll::bring_into_view(int place, int margin) {
    if (centred_ && place == text_->selection().cursor) {
        centre_cursor();
        return;
    }
    find_top();
    const TextLayout::Row row = layout_->row_of(place);
    const int whole = whole_rows();
    margin = std::clamp(margin, 0, (whole - 1) / 2);
    const auto before = [](TextLayout::Row a, TextLayout::Row b) {
        return a.line < b.line || (a.line == b.line && a.row < b.row);
    };
    // The text's ends need no room beyond them: moved() stops there.
    if (before(row, top_) || before(layout_->moved(row, -margin), top_)) {
        put_at_top(layout_->moved(row, -margin));
    } else if (const TextLayout::Row last = layout_->moved(top_, whole - 1);
               before(last, layout_->moved(row, margin))) {
        put_at_top(layout_->moved(layout_->moved(row, margin), 1 - whole));
    }
    bring_across(place, place);
}

void RowScroll::bring_across(int from, int to) {
    GtkAdjustment* across = across_.adjustment.get();
    if (across == nullptr || layout_->room().wrap) {
        return;
    }
    const double a = layout_->x_of(from);
    const double b = layout_->x_of(to);
    const double page = gtk_adjustment_get_page_size(across);
    const double beside = std::min(3 * height_, page / 4);
    const double left = std::max(0.0, std::min(a, b) - beside);
    const double right = std::max(a, b) + 2 * kEdge + beside;
    // The bar may not know yet how wide the line is.
    gtk_adjustment_set_upper(across, std::max(gtk_adjustment_get_upper(across), right));
    double value = gtk_adjustment_get_value(across);
    value = std::max(value, right - page);
    value = std::min(value, left);
    gtk_adjustment_set_value(across, value);
}

void RowScroll::scroll_across(double distance) {
    if (GtkAdjustment* across = across_.adjustment.get()) {
        gtk_adjustment_set_value(across, gtk_adjustment_get_value(across) + distance);
    }
}

} // namespace vermilion::ui
