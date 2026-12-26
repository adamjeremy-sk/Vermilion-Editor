// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Keeps the highlights with their buffer and draws them row by row.

#include "ui/search_marks.h"

#include <gtksourceview/gtksource.h>

#include <algorithm>

#include "ui/view_rows.h"

namespace vermilion::ui {

namespace {

constexpr const char* kMatchesKey = "vermilion-search-matches";
constexpr const char* kViewKey = "vermilion-view";

void free_view(gpointer data) {
    auto* view = static_cast<GWeakRef*>(data);
    g_weak_ref_clear(view);
    delete view;
}

// The scheme's colour for a match; GtkSourceView's own yellow when it has none.
GdkRGBA mark_colour(GtkTextBuffer* buffer) {
    GdkRGBA colour{1.0F, 1.0F, 0.47F, 1.0F};
    GtkSourceStyleScheme* scheme =
        gtk_source_buffer_get_style_scheme(GTK_SOURCE_BUFFER(buffer)); // borrowed
    GtkSourceStyle* style =
        scheme != nullptr ? gtk_source_style_scheme_get_style(scheme, "search-match") : nullptr;
    if (style != nullptr) {
        g_autofree char* text = nullptr;
        g_object_get(style, "background", &text, nullptr);
        if (text != nullptr) {
            gdk_rgba_parse(&colour, text);
        }
    }
    return colour;
}

// Letters that are written from right to left: beside others in one row, characters that follow
// each other need not stand beside each other.
bool runs_to_the_left(gunichar c) {
    return (c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) ||
           (c >= 0xFE70 && c <= 0xFEFF) || (c >= 0x10800 && c <= 0x10FFF) ||
           (c >= 0x1E800 && c <= 0x1EFFF);
}

bool has_such(const GtkTextIter& from, const GtkTextIter& to) {
    for (GtkTextIter at = from; gtk_text_iter_compare(&at, &to) < 0;) {
        if (runs_to_the_left(gtk_text_iter_get_char(&at))) {
            return true;
        }
        if (!gtk_text_iter_forward_char(&at)) {
            break;
        }
    }
    return false;
}

// Draws the background of [start, end), which lies in one row and has a character.
class RowPainter {
public:
    RowPainter(GtkTextView* view, GtkSnapshot* snapshot, const GdkRGBA& colour,
               const GtkTextIter& from, const GtkTextIter& to)
        : view_(view), snapshot_(snapshot), colour_(colour), one_by_one_(has_such(from, to)) {}

    void paint(const GtkTextIter& start, const GtkTextIter& end) {
        if (one_by_one_) {
            GtkTextIter at = start;
            while (gtk_text_iter_compare(&at, &end) < 0) {
                const GdkRectangle place = place_of_character(view_, at);
                fill(place.x, place.x + place.width, place);
                gtk_text_iter_forward_char(&at);
            }
            return;
        }
        GtkTextIter last = end;
        gtk_text_iter_backward_char(&last);
        const GdkRectangle first = place_of_character(view_, start);
        const GdkRectangle final = place_of_character(view_, last);
        fill(first.x, final.x + final.width, first);
    }

private:
    void fill(int left, int right, const GdkRectangle& row) {
        if (right > left) {
            const graphene_rect_t box = GRAPHENE_RECT_INIT(
                static_cast<float>(left), static_cast<float>(row.y),
                static_cast<float>(right - left), static_cast<float>(row.height));
            gtk_snapshot_append_color(snapshot_, &colour_, &box);
        }
    }

    GtkTextView* view_;
    GtkSnapshot* snapshot_;
    const GdkRGBA& colour_;
    bool one_by_one_;
};

// The highlights of the characters [from, to) of one row. Matches that touch are one piece.
void draw_row(GtkTextView* view, GtkSnapshot* snapshot, const GdkRGBA& colour,
              const std::vector<TextMatch>& matches, const GtkTextIter& from,
              const GtkTextIter& to) {
    // In a very long row each piece takes its time to measure.
    constexpr int kMostInRow = 200;
    const int first = gtk_text_iter_get_offset(&from);
    const int last = gtk_text_iter_get_offset(&to);
    auto match = std::upper_bound(matches.begin(), matches.end(), first,
                                  [](int at, const TextMatch& one) { return at < one.end; });
    if (match == matches.end() || match->start >= last) {
        return;
    }
    RowPainter painter(view, snapshot, colour, from, to);
    for (int drawn = 0; match != matches.end() && match->start < last && drawn < kMostInRow;
         ++drawn) {
        const int start = std::max(match->start, first);
        int end = match->end;
        for (++match; match != matches.end() && match->start == end && end < last; ++match) {
            end = match->end;
        }
        GtkTextIter begin = from;
        gtk_text_iter_forward_chars(&begin, start - first);
        GtkTextIter stop = from;
        gtk_text_iter_forward_chars(&stop, std::min(end, last) - first);
        painter.paint(begin, stop);
    }
}

} // namespace

void remember_view_of(GtkTextBuffer* buffer, GtkTextView* view) {
    auto* held = new GWeakRef;
    g_weak_ref_init(held, view);
    g_object_set_data_full(G_OBJECT(buffer), kViewKey, held, &free_view);
}

void show_search_marks(GtkTextBuffer* buffer, const std::vector<TextMatch>* matches) {
    g_object_set_data(G_OBJECT(buffer), kMatchesKey, const_cast<std::vector<TextMatch>*>(matches));
    auto* held = static_cast<GWeakRef*>(g_object_get_data(G_OBJECT(buffer), kViewKey));
    gpointer view = held != nullptr ? g_weak_ref_get(held) : nullptr; // a reference of ours
    if (view != nullptr) {
        gtk_widget_queue_draw(GTK_WIDGET(view));
        g_object_unref(view);
    }
}

void draw_search_marks(GtkTextView* view, GtkSnapshot* snapshot) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
    const auto* matches = static_cast<const std::vector<TextMatch>*>(
        g_object_get_data(G_OBJECT(buffer), kMatchesKey));
    if (matches == nullptr || matches->empty() || !GTK_SOURCE_IS_BUFFER(buffer)) {
        return;
    }
    const GdkRGBA colour = mark_colour(buffer);
    for_rows_in_view(view,
                     [&](const GtkTextIter& from, const GtkTextIter& to, const GdkRectangle&) {
                         draw_row(view, snapshot, colour, *matches, from, to);
                     });
}

} // namespace vermilion::ui
