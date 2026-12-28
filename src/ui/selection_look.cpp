// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Two empty boxes with the names of GTK's nodes, and the colour that is painted for the inner one.

#include "ui/selection_look.h"

namespace vermilion::ui {

namespace {

constexpr int kSide = 8; // pixels; any size has the same colour

GtkWidget* node_named(const char* name) {
    return GTK_WIDGET(g_object_new(GTK_TYPE_BOX, "css-name", name, "accessible-role",
                                   GTK_ACCESSIBLE_ROLE_NONE, "can-target", FALSE, "hexpand", TRUE,
                                   "vexpand", TRUE, nullptr));
}

// The colour that is painted last, on top of the others.
void last_colour(GskRenderNode* node, std::optional<GdkRGBA>* found) {
    switch (gsk_render_node_get_node_type(node)) {
    case GSK_COLOR_NODE:
        *found = *gsk_color_node_get_color(node);
        break;
    case GSK_CONTAINER_NODE:
        for (guint i = 0; i < gsk_container_node_get_n_children(node); ++i) {
            last_colour(gsk_container_node_get_child(node, i), found);
        }
        break;
    case GSK_TRANSFORM_NODE:
        last_colour(gsk_transform_node_get_child(node), found);
        break;
    case GSK_CLIP_NODE:
        last_colour(gsk_clip_node_get_child(node), found);
        break;
    case GSK_ROUNDED_CLIP_NODE:
        last_colour(gsk_rounded_clip_node_get_child(node), found);
        break;
    default:
        break;
    }
}

} // namespace

SelectionLook::SelectionLook(GtkWidget* view)
    : view_(view), text_(node_named("text")), selected_(node_named("selection")) {
    gtk_box_append(GTK_BOX(text_), selected_);
    gtk_widget_set_parent(text_, view_);
    // The view goes with this object, so nothing is left to be disconnected.
    g_signal_connect_swapped(view_, "notify::has-focus",
                             G_CALLBACK(+[](SelectionLook* self) { self->focus_changed(); }), this);
}

void SelectionLook::drop() {
    g_signal_handlers_disconnect_by_data(view_, this);
    g_clear_pointer(&text_, gtk_widget_unparent);
    selected_ = nullptr;
}

void SelectionLook::focus_changed() const {
    const auto flags =
        static_cast<GtkStateFlags>(GTK_STATE_FLAG_FOCUSED | GTK_STATE_FLAG_FOCUS_WITHIN);
    if (gtk_widget_has_focus(view_) != FALSE) {
        gtk_widget_set_state_flags(selected_, flags, FALSE);
    } else {
        gtk_widget_unset_state_flags(selected_, flags);
    }
    gtk_widget_queue_draw(view_);
}

void SelectionLook::place() const {
    int least = 0;
    gtk_widget_measure(text_, GTK_ORIENTATION_HORIZONTAL, -1, &least, nullptr, nullptr, nullptr);
    const GtkAllocation area{0, 0, MAX(kSide, least), kSide};
    gtk_widget_size_allocate(text_, &area, -1);
}

ViewPainter::Selected SelectionLook::colours() const {
    ViewPainter::Selected found;
    GtkSnapshot* snapshot = gtk_snapshot_new();
    gtk_widget_snapshot_child(text_, selected_, snapshot);
    if (GskRenderNode* node = gtk_snapshot_free_to_node(snapshot)) {
        last_colour(node, &found.ground);
        gsk_render_node_unref(node);
    }
    if (found.ground.has_value()) {
        GdkRGBA letters;
        gtk_widget_get_color(selected_, &letters);
        found.letters = letters;
    }
    return found;
}

} // namespace vermilion::ui
