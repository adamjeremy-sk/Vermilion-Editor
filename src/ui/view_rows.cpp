// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Walks through the rows in view by the text itself.

#include "ui/view_rows.h"

namespace vermilion::ui {

GdkRectangle place_of_character(GtkTextView* view, const GtkTextIter& at) {
    GdkRectangle place;
    gtk_text_view_get_iter_location(view, &at, &place);
    if (place.width < 0) {
        place.x += place.width;
        place.width = -place.width;
    }
    return place;
}

namespace {

// A row of this many characters is one very long line without word wrap: only its part between the
// edges of the view is looked at.
constexpr int kLongRow = 2000;

// What is in view of the row that begins at `start` and ends at `end`: the whole row, or, of a long
// one, the characters between the edges of the view.
void row_in_view(GtkTextView* view, const GdkRectangle& visible, const GtkTextIter& start,
                 const GtkTextIter& end, GtkTextIter* from, GtkTextIter* to) {
    *from = start;
    *to = end;
    if (gtk_text_iter_get_offset(&end) - gtk_text_iter_get_offset(&start) <= kLongRow) {
        return;
    }
    const GdkRectangle place = place_of_character(view, start);
    const int middle = place.y + place.height / 2;
    gtk_text_view_get_iter_at_location(view, from, visible.x, middle);
    gtk_text_view_get_iter_at_location(view, to, visible.x + visible.width, middle);
    gtk_text_iter_order(from, to);
    gtk_text_iter_forward_char(to);
}

} // namespace

// From one row to the next by the text and never by a height: in a row of several fonts a character
// can be less high than its row, and a step by its height ends in the same row again.
void for_rows_in_view(GtkTextView* view,
                      const std::function<void(const GtkTextIter& from, const GtkTextIter& to,
                                               const GdkRectangle& visible)>& row) {
    GdkRectangle visible;
    gtk_text_view_get_visible_rect(view, &visible);
    GtkTextIter start;
    gtk_text_view_get_iter_at_location(view, &start, visible.x, visible.y);
    gtk_text_view_backward_display_line_start(view, &start);
    while (place_of_character(view, start).y < visible.y + visible.height) {
        GtkTextIter end = start;
        gtk_text_view_forward_display_line_end(view, &end);
        GtkTextIter from;
        GtkTextIter to;
        row_in_view(view, visible, start, end, &from, &to);
        row(from, to, visible);
        GtkTextIter next = start;
        if (!gtk_text_view_forward_display_line(view, &next) ||
            gtk_text_iter_compare(&next, &start) <= 0) {
            break; // the last row
        }
        gtk_text_view_backward_display_line_start(view, &next);
        if (gtk_text_iter_compare(&next, &start) <= 0) {
            break;
        }
        start = next;
    }
}

} // namespace vermilion::ui
