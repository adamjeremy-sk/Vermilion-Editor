// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Draws the buttons of a choice and says which rows can be clicked.

#include "ui/diff_choice_column.h"

#include <algorithm>
#include <utility>

namespace vermilion::ui {

namespace {

// The gap round a button and the corners of it, in pixels.
constexpr float kGap = 1.0f;
constexpr float kCorner = 4.0f;
constexpr int kIconSize = 16;

void draw_frame(GtkSnapshot* snapshot, const graphene_rect_t& box, const GdkRGBA& ink,
                bool under_pointer) {
    GskRoundedRect frame;
    gsk_rounded_rect_init_from_rect(&frame, &box, kCorner);
    GdkRGBA fill = ink;
    fill.alpha *= under_pointer ? 0.25f : 0.08f;
    gtk_snapshot_push_rounded_clip(snapshot, &frame);
    gtk_snapshot_append_color(snapshot, &fill, &box);
    gtk_snapshot_pop(snapshot);
    GdkRGBA edge = ink;
    edge.alpha *= 0.45f;
    const float widths[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    const GdkRGBA edges[4] = {edge, edge, edge, edge};
    gtk_snapshot_append_border(snapshot, &frame, widths, edges);
}

} // namespace

void DiffChoiceColumn::set_rows(std::vector<std::size_t> rows, bool on) {
    rows_ = std::move(rows);
    on_ = on;
}

bool DiffChoiceColumn::has(std::size_t row) const {
    return std::binary_search(rows_.begin(), rows_.end(), row);
}

GtkIconPaintable* DiffChoiceColumn::icon_of(int size) {
    if (!icon_ || icon_size_ != size) {
        GtkWidget* widget = GTK_WIDGET(view_);
        GtkIconTheme* theme =
            gtk_icon_theme_get_for_display(gtk_widget_get_display(widget)); // borrowed
        icon_ = gtkx::ObjectPtr<GtkIconPaintable>::adopt(gtk_icon_theme_lookup_icon(
            theme, icon_name_.c_str(), nullptr, size, gtk_widget_get_scale_factor(widget),
            gtk_widget_get_direction(widget), GTK_ICON_LOOKUP_FORCE_SYMBOLIC));
        icon_size_ = size;
    }
    return icon_.get();
}

void DiffChoiceColumn::draw(GtkSnapshot* snapshot, const GutterLine& line) {
    if (line.height <= 0 || !has(static_cast<std::size_t>(line.number))) {
        return;
    }
    GdkRGBA ink;
    // The colour of the text: the gutter's own, that of the numbers, would look switched off.
    gtk_widget_get_color(GTK_WIDGET(view_), &ink);
    ink.alpha = on_ ? 1.0f : 0.35f;
    const graphene_rect_t box = GRAPHENE_RECT_INIT(kGap, static_cast<float>(line.top) + kGap,
                                                   static_cast<float>(wide_) - 2 * kGap,
                                                   static_cast<float>(line.height) - 2 * kGap);
    draw_frame(snapshot, box, ink, on_ && line.pointer);
    const int size = std::min({kIconSize, line.height - 4, wide_ - 4});
    if (size <= 0) {
        return;
    }
    gtk_snapshot_save(snapshot);
    const graphene_point_t at =
        GRAPHENE_POINT_INIT(static_cast<float>((wide_ - size) / 2),
                            static_cast<float>(line.top + (line.height - size) / 2));
    gtk_snapshot_translate(snapshot, &at);
    gtk_symbolic_paintable_snapshot_symbolic(GTK_SYMBOLIC_PAINTABLE(icon_of(size)), snapshot, size,
                                             size, &ink, 1);
    gtk_snapshot_restore(snapshot);
}

void DiffChoiceColumn::clicked(const GtkTextIter& line, int /*presses*/, GdkModifierType /*keys*/) {
    const std::function<void(std::size_t)> run = chosen_;
    if (run) {
        run(static_cast<std::size_t>(gtk_text_iter_get_line(&line)));
    }
}

} // namespace vermilion::ui
