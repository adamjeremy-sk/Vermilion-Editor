// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Keeps the highlights with their buffer and draws them row by row.

#include "ui/search_marks.h"

#include <algorithm>

#include "ui/editor_scheme.h"
#include "ui/text_colours.h"
#include "ui/view_rows.h"

namespace vermilion::ui {

namespace {

constexpr const char* kMatchesKey = "vermilion-search-matches";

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

void show_search_marks(GtkTextBuffer* buffer, const std::vector<TextMatch>* matches) {
    g_object_set_data(G_OBJECT(buffer), kMatchesKey, const_cast<std::vector<TextMatch>*>(matches));
    draw_view_of(buffer);
}

void draw_search_marks(GtkTextView* view, GtkSnapshot* snapshot) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
    const auto* matches = static_cast<const std::vector<TextMatch>*>(
        g_object_get_data(G_OBJECT(buffer), kMatchesKey));
    if (matches == nullptr || matches->empty()) {
        return;
    }
    constexpr GdkRGBA kYellow{1.0F, 1.0F, 0.47F, 1.0F};
    const GdkRGBA colour = scheme_colour(TextColours::of(buffer).scheme(), "search-match",
                                         &TextStyle::background, kYellow);
    for_rows_in_view(view,
                     [&](const GtkTextIter& from, const GtkTextIter& to, const GdkRectangle&) {
                         draw_row(view, snapshot, colour, *matches, from, to);
                     });
}

} // namespace vermilion::ui
