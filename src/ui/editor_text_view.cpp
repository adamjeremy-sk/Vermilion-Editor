// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The editor text view: a final subclass of the code view that dots the misspelt words in view.

#include "ui/editor_text_view.h"

#include <algorithm>

#include "ui/clipboard_reader.h"
#include "ui/code_view.h"
#include "ui/kept_by_gtk.h"
#include "ui/search_marks.h"
#include "ui/view_rows.h"

G_DECLARE_FINAL_TYPE(VermilionEditorTextView, vermilion_editor_text_view, VERMILION,
                     EDITOR_TEXT_VIEW, VermilionCodeView)

struct _VermilionEditorTextView {
    VermilionCodeView parent_instance;
    const vermilion::TextRanges* underline; // borrowed; null underlines nothing
    GdkRGBA colour;
};

G_DEFINE_FINAL_TYPE(VermilionEditorTextView, vermilion_editor_text_view,
                    vermilion_code_view_get_type())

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

// Dots [start, end), which lies in one row. Only its two ends are measured: each measuring takes
// longer the longer the line is.
void dot_range(GtkTextView* view, GtkSnapshot* snapshot, const GdkRGBA& colour,
               const GtkTextIter& start, const GtkTextIter& end, const GdkRectangle& visible) {
    GtkTextIter last = end;
    gtk_text_iter_backward_char(&last);
    const GdkRectangle first = vermilion::ui::place_of_character(view, start);
    const GdkRectangle final = vermilion::ui::place_of_character(view, last);
    // Whole periods are left out, so that the dots stand still while the text moves sideways.
    int left = std::min(first.x, final.x);
    left += std::max(visible.x - left, 0) / vermilion::ui::kMisspeltPeriod *
            vermilion::ui::kMisspeltPeriod;
    const int right =
        std::min(std::max(first.x + first.width, final.x + final.width), visible.x + visible.width);
    dot_row(snapshot, colour, left, right - left, first.y, first.height);
}

// The ranges that are in [from, to), a part of one row.
void dot_part(GtkTextView* view, const vermilion::TextRanges& ranges, const GdkRGBA& colour,
              GtkSnapshot* snapshot, const GtkTextIter& from, const GtkTextIter& to,
              const GdkRectangle& visible) {
    const int first = gtk_text_iter_get_offset(&from);
    const int last = gtk_text_iter_get_offset(&to);
    for (auto range = ranges.ending_after(first); range.has_value() && range->from < last;
         range = ranges.ending_after(range->to)) {
        GtkTextIter start = from;
        gtk_text_iter_forward_chars(&start, std::max(range->from - first, 0));
        GtkTextIter end = from;
        gtk_text_iter_forward_chars(&end, std::min(range->to, last) - first);
        dot_range(view, snapshot, colour, start, end, visible);
    }
}

// Whether a range may be in view: that is known at once, and the rows are looked at with each
// blinking of the cursor.
bool in_view(GtkTextView* view, const vermilion::TextRanges& ranges) {
    GdkRectangle visible;
    gtk_text_view_get_visible_rect(view, &visible);
    GtkTextIter at;
    gtk_text_view_get_line_at_y(view, &at, visible.y, nullptr);
    const auto range = ranges.ending_after(gtk_text_iter_get_offset(&at));
    if (!range.has_value()) {
        return false;
    }
    gtk_text_view_get_line_at_y(view, &at, visible.y + visible.height, nullptr);
    gtk_text_iter_forward_line(&at);
    return range->from <= gtk_text_iter_get_offset(&at);
}

// Every range that is in view, row by row.
void dot_ranges(GtkTextView* view, const vermilion::TextRanges& ranges, const GdkRGBA& colour,
                GtkSnapshot* snapshot) {
    if (!in_view(view, ranges)) {
        return;
    }
    vermilion::ui::for_rows_in_view(
        view, [&](const GtkTextIter& from, const GtkTextIter& to, const GdkRectangle& visible) {
            dot_part(view, ranges, colour, snapshot, from, to, visible);
        });
}

void snapshot_layer(GtkTextView* view, GtkTextViewLayer layer, GtkSnapshot* snapshot) {
    GTK_TEXT_VIEW_CLASS(vermilion_editor_text_view_parent_class)
        ->snapshot_layer(view, layer, snapshot);
    if (layer == GTK_TEXT_VIEW_LAYER_BELOW_TEXT) {
        vermilion::ui::draw_search_marks(view, snapshot);
    }
    VermilionEditorTextView* self = VERMILION_EDITOR_TEXT_VIEW(view);
    if (layer == GTK_TEXT_VIEW_LAYER_ABOVE_TEXT && self->underline != nullptr) {
        dot_ranges(view, *self->underline, self->colour, snapshot);
    }
}

} // namespace

static void vermilion_editor_text_view_class_init(VermilionEditorTextViewClass* klass) {
    GTK_TEXT_VIEW_CLASS(klass)->snapshot_layer = snapshot_layer;
    vermilion::ui::copy_plain_text(GTK_TEXT_VIEW_CLASS(klass));
    vermilion::ui::paste_plain_text(GTK_TEXT_VIEW_CLASS(klass));
}

static void vermilion_editor_text_view_init(VermilionEditorTextView* self) {
    self->underline = nullptr;
    gdk_rgba_parse(&self->colour, vermilion::ui::kMisspeltLight);
    vermilion::ui::add_middle_click(GTK_TEXT_VIEW(self));
}

namespace vermilion::ui {

GtkWidget* editor_text_view_new(GtkTextBuffer* buffer) {
    return GTK_WIDGET(
        g_object_new(vermilion_editor_text_view_get_type(), "buffer", buffer, nullptr));
}

void editor_text_view_set_underline(GtkWidget* view, const TextRanges* ranges) {
    g_return_if_fail(is_editor_text_view(view));
    VERMILION_EDITOR_TEXT_VIEW(view)->underline = ranges;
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
