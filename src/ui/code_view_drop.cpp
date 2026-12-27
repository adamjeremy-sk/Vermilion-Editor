// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// CodeView: text that is moved with the mouse, and a colour that is dropped on the text.

#include <gtk/gtk.h>

#include <array>
#include <cstdio>
#include <string>
#include <string_view>

#include "gtkx/object_ptr.h"
#include "gtkx/string.h"
#include "ui/code_view.h"

namespace vermilion::ui {

namespace {

// GTK's own names for these.
constexpr const char* kDropMark = "gtk_drag_target";
constexpr const char* kTextOfABuffer = "GtkTextBufferContent";

// GTK's drop target for text, which the view has from its birth. Null in a GTK that has none.
GtkDropTarget* text_target(GtkTextView* view) {
    auto controllers =
        gtkx::ObjectPtr<GListModel>::adopt(gtk_widget_observe_controllers(GTK_WIDGET(view)));
    for (guint i = 0; i < g_list_model_get_n_items(controllers.get()); ++i) {
        auto item =
            gtkx::ObjectPtr<GObject>::adopt(G_OBJECT(g_list_model_get_item(controllers.get(), i)));
        if (!GTK_IS_DROP_TARGET(item.get())) {
            continue;
        }
        gsize count = 0;
        const GType* types = gtk_drop_target_get_gtypes(GTK_DROP_TARGET(item.get()), &count);
        if (count == 1 && types[0] == G_TYPE_STRING) {
            return GTK_DROP_TARGET(item.get()); // the view keeps it
        }
    }
    return nullptr;
}

// Whether `drop` moves the selected text of this very view, which is `text`.
bool moves_own_text(GdkDrop* drop, GtkTextBuffer* buffer, std::string_view text) {
    GdkDrag* drag = drop != nullptr ? gdk_drop_get_drag(drop) : nullptr; // of this program
    if (drag == nullptr || (gdk_drop_get_actions(drop) & GDK_ACTION_MOVE) == 0 ||
        std::string_view(G_OBJECT_TYPE_NAME(gdk_drag_get_content(drag))) != kTextOfABuffer) {
        return false;
    }
    GtkTextIter from;
    GtkTextIter to;
    return gtk_text_buffer_get_selection_bounds(buffer, &from, &to) != FALSE &&
           gtkx::take_string(gtk_text_buffer_get_text(buffer, &from, &to, TRUE)) == text;
}

} // namespace

// GTK puts moved text in at the new place, and takes it from the old one when the drag has ended:
// two steps of Undo, with the text there twice in between. Here both are one step, and GTK, which
// remembers the old place by two marks, finds nothing between them any more.
gboolean CodeView::drop_text(GtkDropTarget* target, const char* text) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view_);         // borrowed
    GtkTextMark* mark = gtk_text_buffer_get_mark(buffer, kDropMark); // borrowed
    if (mark == nullptr || text == nullptr || gtk_text_view_get_editable(view_) == FALSE) {
        return FALSE;
    }
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(buffer, &at, mark);
    GtkTextIter from;
    GtkTextIter to;
    const bool own = moves_own_text(gtk_drop_target_get_current_drop(target), buffer, text);
    if (own) {
        gtk_text_buffer_get_selection_bounds(buffer, &from, &to);
        if (gtk_text_iter_in_range(&at, &from, &to) != FALSE || gtk_text_iter_equal(&at, &to)) {
            return FALSE; // onto itself
        }
    }
    gtk_text_buffer_begin_user_action(buffer);
    gtk_text_buffer_insert(buffer, &at, text, -1);
    if (own) {
        gtk_text_buffer_get_selection_bounds(buffer, &from, &to);
        gtk_text_buffer_delete(buffer, &from, &to);
    }
    gtk_text_buffer_get_iter_at_mark(buffer, &at, mark);
    gtk_text_buffer_place_cursor(buffer, &at);
    gtk_text_buffer_end_user_action(buffer);
    gtk_text_mark_set_visible(mark, FALSE); // GTK left it standing there like a second cursor
    return TRUE;
}

void CodeView::take_text_drop() {
    GtkDropTarget* target = text_target(view_);
    const guint signal = g_signal_lookup("drop", GTK_TYPE_DROP_TARGET);
    constexpr auto kByGtk = static_cast<GSignalMatchType>(G_SIGNAL_MATCH_ID | G_SIGNAL_MATCH_DATA);
    if (target == nullptr || g_signal_handlers_disconnect_matched(target, kByGtk, signal, 0,
                                                                  nullptr, nullptr, view_) == 0) {
        return;
    }
    text_dropped_ = gtkx::connect<gboolean(GtkDropTarget*, const GValue*, double, double)>(
        target, "drop", [this](GtkDropTarget* from, const GValue* value, double, double) {
            return drop_text(from, g_value_get_string(value));
        });
}

// A colour from another program goes in as it is written in a style sheet.
void CodeView::add_colour_drop() {
    GtkDropTarget* target = gtk_drop_target_new(GDK_TYPE_RGBA, GDK_ACTION_COPY);
    gtk_drop_target_set_preload(target, TRUE);
    using Drop = gboolean (*)(GtkDropTarget*, const GValue*, double, double, gpointer);
    const Drop drop = [](GtkDropTarget*, const GValue* value, double x, double y,
                         gpointer data) -> gboolean {
        auto* view = static_cast<GtkTextView*>(data);
        const auto* colour = static_cast<const GdkRGBA*>(g_value_get_boxed(value));
        if (colour == nullptr || gtk_text_view_get_editable(view) == FALSE) {
            return FALSE;
        }
        std::string text;
        if (colour->alpha == 1.0F) {
            const auto part = [](float share) { return static_cast<int>(share * 255.0F + 0.5F); };
            std::array<char, 8> hex{};
            std::snprintf(hex.data(), hex.size(), "#%02X%02X%02X", part(colour->red),
                          part(colour->green), part(colour->blue));
            text = hex.data();
        } else {
            text = gtkx::take_string(gdk_rgba_to_string(colour));
        }
        int left = 0;
        int top = 0;
        gtk_text_view_window_to_buffer_coords(view, GTK_TEXT_WINDOW_WIDGET, static_cast<int>(x),
                                              static_cast<int>(y), &left, &top);
        GtkTextIter at;
        gtk_text_view_get_iter_at_location(view, &at, left, top);
        GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
        gtk_text_buffer_insert(buffer, &at, text.c_str(), static_cast<int>(text.size()));
        gtk_text_buffer_place_cursor(buffer, &at);
        return TRUE;
    };
    g_signal_connect(target, "drop", G_CALLBACK(drop), view_);
    gtk_widget_add_controller(GTK_WIDGET(view_), GTK_EVENT_CONTROLLER(target));
}

} // namespace vermilion::ui
