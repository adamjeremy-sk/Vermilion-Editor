// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Walks through the rows in view by the text itself.

#include "ui/view_rows.h"

namespace vermilion::ui {

namespace {

constexpr const char* kViewKey = "vermilion-view";

void free_view(gpointer data) {
    auto* view = static_cast<GWeakRef*>(data);
    g_weak_ref_clear(view);
    delete view;
}

} // namespace

void remember_view_of(GtkTextBuffer* buffer, GtkTextView* view) {
    auto* held = new GWeakRef;
    g_weak_ref_init(held, view);
    g_object_set_data_full(G_OBJECT(buffer), kViewKey, held, &free_view);
}

gtkx::ObjectPtr<GtkTextView> view_of(GtkTextBuffer* buffer) {
    auto* held = static_cast<GWeakRef*>(g_object_get_data(G_OBJECT(buffer), kViewKey));
    gpointer view = held != nullptr ? g_weak_ref_get(held) : nullptr; // a full reference
    return gtkx::ObjectPtr<GtkTextView>::adopt(static_cast<GtkTextView*>(view));
}

void draw_view_of(GtkTextBuffer* buffer) {
    const auto view = view_of(buffer);
    if (view) {
        gtk_widget_queue_draw(GTK_WIDGET(view.get()));
    }
}

bool runs_to_the_left(gunichar c) {
    return (c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) ||
           (c >= 0xFE70 && c <= 0xFEFF) || (c >= 0x10800 && c <= 0x10FFF) ||
           (c >= 0x1E800 && c <= 0x1EFFF);
}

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
