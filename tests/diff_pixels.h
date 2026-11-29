// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Helpers of the diff display tests: a text view rendered to pixels, and the colours of its rows.

#pragma once

#include <gtk/gtk.h>

#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

namespace diff_pixels {

// Runs the main loop for about `ms` milliseconds.
inline void spin(int ms) {
    const gint64 end = g_get_monotonic_time() + static_cast<gint64>(ms) * 1000;
    while (g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
    }
}

inline GdkRGBA rgba(const char* text) {
    GdkRGBA colour{};
    gdk_rgba_parse(&colour, text);
    return colour;
}

// A widget rendered as it is drawn on the screen: four bytes a pixel, blue, green, red, alpha.
struct Picture {
    int width = 0;
    int height = 0;
    std::vector<guchar> bytes;

    // "#RRGGBB" of the pixel at (x, y), "(outside)" off the picture.
    std::string at(int x, int y) const {
        if (bytes.empty() || x < 0 || x >= width || y < 0 || y >= height) {
            return "(outside)";
        }
        const std::size_t first = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                                   static_cast<std::size_t>(x)) *
                                  4;
        char text[8];
        std::snprintf(text, sizeof text, "#%02X%02X%02X", bytes[first + 2], bytes[first + 1],
                      bytes[first]);
        return text;
    }
};

// The drawing of `widget` (shown in a window) as a tree of render nodes; the caller unrefs it.
inline GskRenderNode* drawing_of(GtkWidget* widget) {
    GdkPaintable* paintable = gtk_widget_paintable_new(widget);
    GtkSnapshot* snapshot = gtk_snapshot_new();
    gdk_paintable_snapshot(paintable, snapshot, gtk_widget_get_width(widget),
                           gtk_widget_get_height(widget));
    GskRenderNode* node = gtk_snapshot_free_to_node(snapshot);
    g_object_unref(paintable);
    return node;
}

// `widget` rendered to pixels with the Cairo renderer; an empty picture when that fails.
inline Picture picture_of(GtkWidget* widget) {
    Picture picture;
    GskRenderNode* node = drawing_of(widget);
    GskRenderer* renderer = gsk_cairo_renderer_new();
    if (node != nullptr &&
        gsk_renderer_realize_for_display(renderer, gdk_display_get_default(), nullptr)) {
        GdkTexture* texture = gsk_renderer_render_texture(renderer, node, nullptr);
        picture.width = gdk_texture_get_width(texture);
        picture.height = gdk_texture_get_height(texture);
        picture.bytes.resize(static_cast<std::size_t>(picture.width) *
                             static_cast<std::size_t>(picture.height) * 4);
        gdk_texture_download(texture, picture.bytes.data(), static_cast<gsize>(picture.width) * 4);
        g_object_unref(texture);
        gsk_renderer_unrealize(renderer);
    }
    g_object_unref(renderer);
    if (node != nullptr) {
        gsk_render_node_unref(node);
    }
    return picture;
}

// How many colour rectangles of exactly `wanted` the tree under `node` holds.
inline int count_colour(GskRenderNode* node, const GdkRGBA& wanted) {
    switch (gsk_render_node_get_node_type(node)) {
    case GSK_COLOR_NODE:
        return gdk_rgba_equal(gsk_color_node_get_color(node), &wanted) ? 1 : 0;
    case GSK_CONTAINER_NODE: {
        int found = 0;
        for (guint i = 0; i < gsk_container_node_get_n_children(node); ++i) {
            found += count_colour(gsk_container_node_get_child(node, i), wanted);
        }
        return found;
    }
    case GSK_CLIP_NODE:
        return count_colour(gsk_clip_node_get_child(node), wanted);
    case GSK_ROUNDED_CLIP_NODE:
        return count_colour(gsk_rounded_clip_node_get_child(node), wanted);
    case GSK_TRANSFORM_NODE:
        return count_colour(gsk_transform_node_get_child(node), wanted);
    case GSK_OPACITY_NODE:
        return count_colour(gsk_opacity_node_get_child(node), wanted);
    case GSK_DEBUG_NODE:
        return count_colour(gsk_debug_node_get_child(node), wanted);
    default:
        return 0;
    }
}

// How many rectangles of `colour` the drawing of `widget` holds, on the screen or not.
inline int rectangles_of(GtkWidget* widget, const char* colour) {
    GskRenderNode* node = drawing_of(widget);
    const int found = node != nullptr ? count_colour(node, rgba(colour)) : 0;
    if (node != nullptr) {
        gsk_render_node_unref(node);
    }
    return found;
}

// The top and the height of row `row` (line `row` of the buffer) in the view's own coordinates.
inline void row_place(GtkTextView* view, int row, int& top, int& height) {
    GtkTextIter line;
    gtk_text_buffer_get_iter_at_line(gtk_text_view_get_buffer(view), &line, row);
    int buffer_top = 0;
    gtk_text_view_get_line_yrange(view, &line, &buffer_top, &height);
    int x = 0;
    gtk_text_view_buffer_to_window_coords(view, GTK_TEXT_WINDOW_WIDGET, 0, buffer_top, &x, &top);
}

// The colours at `x` across (a negative `x` counts from the right edge) on the first, the middle
// and the last pixel line of `row`, from one rendering of the view.
inline std::vector<std::string> row_pixels(GtkTextView* view, int x, int row) {
    const Picture picture = picture_of(GTK_WIDGET(view));
    int top = 0;
    int height = 0;
    row_place(view, row, top, height);
    const int across = x < 0 ? picture.width + x : x;
    return {picture.at(across, top), picture.at(across, top + height / 2),
            picture.at(across, top + height - 1)};
}

// The colour in the middle of `row` at `x` across.
inline std::string row_pixel(GtkTextView* view, int x, int row) {
    return row_pixels(view, x, row)[1];
}

// The colours along the middle of `row`, from the left edge of the view to the right one.
inline std::vector<std::string> row_across(GtkTextView* view, int row) {
    const Picture picture = picture_of(GTK_WIDGET(view));
    int top = 0;
    int height = 0;
    row_place(view, row, top, height);
    std::vector<std::string> found;
    for (int x = 0; x < picture.width; ++x) {
        found.push_back(picture.at(x, top + height / 2));
    }
    return found;
}

} // namespace diff_pixels
