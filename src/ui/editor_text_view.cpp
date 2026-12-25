// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The editor text view: a final GtkSourceView subclass that dots the misspelt words in view.

#include "ui/editor_text_view.h"

#include <algorithm>

G_DECLARE_FINAL_TYPE(VermilionEditorTextView, vermilion_editor_text_view, VERMILION,
                     EDITOR_TEXT_VIEW, GtkSourceView)

struct _VermilionEditorTextView {
    GtkSourceView parent_instance;
    GtkTextTag* underline; // borrowed from the buffer's tag table; null underlines nothing
    GdkRGBA colour;
};

G_DEFINE_FINAL_TYPE(VermilionEditorTextView, vermilion_editor_text_view, GTK_SOURCE_TYPE_VIEW)

namespace {

// One row of dots from x to x + width at the bottom of a line whose top is y and height `height`
// (buffer coordinates): one dot, repeated along the row.
void dot_row(GtkSnapshot* snapshot, const GdkRGBA& colour, int x, int width, int y, int height) {
    if (width <= 0) {
        return;
    }
    const float top = static_cast<float>(y + height - vermilion::ui::kMisspeltDot);
    const float dot = static_cast<float>(vermilion::ui::kMisspeltDot);
    graphene_rect_t bounds;
    graphene_rect_init(&bounds, static_cast<float>(x), top, static_cast<float>(width), dot);
    graphene_rect_t tile;
    graphene_rect_init(&tile, static_cast<float>(x), top,
                       static_cast<float>(vermilion::ui::kMisspeltPeriod), dot);
    gtk_snapshot_push_repeat(snapshot, &bounds, &tile);
    graphene_rect_t square;
    graphene_rect_init(&square, static_cast<float>(x), top, dot, dot);
    gtk_snapshot_append_color(snapshot, &colour, &square);
    gtk_snapshot_pop(snapshot);
}

// A row of this many characters is one very long line without word wrap: only its part between the
// edges of the view is looked at.
constexpr int kLongRow = 2000;

// Where the character at `at` stands. GTK gives a width below 0 where the text runs from right to
// left.
GdkRectangle place_of(GtkTextView* view, const GtkTextIter& at) {
    GdkRectangle place;
    gtk_text_view_get_iter_location(view, &at, &place);
    if (place.width < 0) {
        place.x += place.width;
        place.width = -place.width;
    }
    return place;
}

// Dots [start, end), which lies in one row. Only its two ends are measured: each measuring takes
// longer the longer the line is.
void dot_range(GtkTextView* view, GtkSnapshot* snapshot, const GdkRGBA& colour,
               const GtkTextIter& start, const GtkTextIter& end, const GdkRectangle& visible) {
    GtkTextIter last = end;
    gtk_text_iter_backward_char(&last);
    const GdkRectangle first = place_of(view, start);
    const GdkRectangle final = place_of(view, last);
    // Whole periods are left out, so that the dots stand still while the text moves sideways.
    int left = std::min(first.x, final.x);
    left += std::max(visible.x - left, 0) / vermilion::ui::kMisspeltPeriod *
            vermilion::ui::kMisspeltPeriod;
    const int right =
        std::min(std::max(first.x + first.width, final.x + final.width), visible.x + visible.width);
    dot_row(snapshot, colour, left, right - left, first.y, first.height);
}

// The ranges of `tag` in [from, to), a part of one row.
void dot_part(GtkTextView* view, GtkTextTag* tag, const GdkRGBA& colour, GtkSnapshot* snapshot,
              const GtkTextIter& from, const GtkTextIter& to, const GdkRectangle& visible) {
    GtkTextIter at = from;
    if (!gtk_text_iter_has_tag(&at, tag) && !gtk_text_iter_forward_to_tag_toggle(&at, tag)) {
        return;
    }
    while (gtk_text_iter_compare(&at, &to) < 0) {
        GtkTextIter stop = at;
        gtk_text_iter_forward_to_tag_toggle(&stop, tag);
        if (gtk_text_iter_compare(&stop, &to) > 0) {
            stop = to;
        }
        dot_range(view, snapshot, colour, at, stop, visible);
        at = stop;
        if (!gtk_text_iter_forward_to_tag_toggle(&at, tag)) {
            break;
        }
    }
}

// The first and the last character of the row at `y`, or of what the view shows of a long one.
// Returns the end of the row in buffer coordinates.
int row_at(GtkTextView* view, const GdkRectangle& visible, int y, GtkTextIter* from,
           GtkTextIter* to) {
    gtk_text_view_get_iter_at_location(view, from, visible.x, y);
    gtk_text_view_get_iter_at_location(view, to, visible.x + visible.width, y);
    const GdkRectangle place = place_of(view, *from);
    GtkTextIter start = *from;
    gtk_text_view_backward_display_line_start(view, &start);
    GtkTextIter end = start;
    gtk_text_view_forward_display_line_end(view, &end);
    if (gtk_text_iter_get_offset(&end) - gtk_text_iter_get_offset(&start) <= kLongRow) {
        *from = start;
        *to = end;
    } else {
        gtk_text_iter_order(from, to);
        gtk_text_iter_forward_char(to);
    }
    return place.y + place.height;
}

// Every range of `tag` that is in view, row by row.
void dot_tag(GtkTextView* view, GtkTextTag* tag, const GdkRGBA& colour, GtkSnapshot* snapshot) {
    GdkRectangle visible;
    gtk_text_view_get_visible_rect(view, &visible);
    GtkTextIter document_end;
    gtk_text_buffer_get_end_iter(gtk_text_view_get_buffer(view), &document_end);
    for (int y = visible.y; y < visible.y + visible.height;) {
        GtkTextIter from;
        GtkTextIter to;
        const int below = row_at(view, visible, y, &from, &to);
        dot_part(view, tag, colour, snapshot, from, to, visible);
        if (below <= y || gtk_text_iter_equal(&to, &document_end)) {
            break; // the last line
        }
        y = below;
    }
}

void snapshot_layer(GtkTextView* view, GtkTextViewLayer layer, GtkSnapshot* snapshot) {
    GTK_TEXT_VIEW_CLASS(vermilion_editor_text_view_parent_class)
        ->snapshot_layer(view, layer, snapshot);
    VermilionEditorTextView* self = VERMILION_EDITOR_TEXT_VIEW(view);
    if (layer == GTK_TEXT_VIEW_LAYER_ABOVE_TEXT && self->underline != nullptr) {
        dot_tag(view, self->underline, self->colour, snapshot);
    }
}

} // namespace

static void vermilion_editor_text_view_class_init(VermilionEditorTextViewClass* klass) {
    GTK_TEXT_VIEW_CLASS(klass)->snapshot_layer = snapshot_layer;
}

static void vermilion_editor_text_view_init(VermilionEditorTextView* self) {
    self->underline = nullptr;
    gdk_rgba_parse(&self->colour, vermilion::ui::kMisspeltLight);
}

namespace vermilion::ui {

GtkWidget* editor_text_view_new(GtkSourceBuffer* buffer) {
    return GTK_WIDGET(
        g_object_new(vermilion_editor_text_view_get_type(), "buffer", buffer, nullptr));
}

void editor_text_view_set_underline(GtkWidget* view, GtkTextTag* tag) {
    g_return_if_fail(is_editor_text_view(view));
    VERMILION_EDITOR_TEXT_VIEW(view)->underline = tag;
    gtk_widget_queue_draw(view);
}

void editor_text_view_set_underline_colour(GtkWidget* view, const GdkRGBA& colour) {
    g_return_if_fail(is_editor_text_view(view));
    VERMILION_EDITOR_TEXT_VIEW(view)->colour = colour;
    gtk_widget_queue_draw(view);
}

GdkRGBA editor_text_view_underline_colour(GtkWidget* view) {
    g_return_val_if_fail(is_editor_text_view(view), GdkRGBA{});
    return VERMILION_EDITOR_TEXT_VIEW(view)->colour;
}

bool is_editor_text_view(GtkWidget* widget) {
    return widget != nullptr && VERMILION_IS_EDITOR_TEXT_VIEW(widget);
}

} // namespace vermilion::ui
