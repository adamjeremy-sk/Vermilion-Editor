// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// release_text(), copy_plain_text() and select_entry().

#include "ui/kept_by_gtk.h"

#include <memory>

namespace vermilion::ui {

namespace {

// False, and the clipboard as it was, with nothing selected.
bool copy_selection(GtkTextView* view) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
    GtkTextIter start;
    GtkTextIter end;
    if (!gtk_text_buffer_get_selection_bounds(buffer, &start, &end)) {
        return false;
    }
    const std::unique_ptr<char, decltype(&g_free)> text(
        gtk_text_buffer_get_text(buffer, &start, &end, TRUE), &g_free);
    gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(view)), text.get());
    return true;
}

} // namespace

void release_text(GtkTextBuffer* buffer) {
    gtk_text_buffer_set_enable_undo(buffer, FALSE);
    g_signal_handlers_block_matched(buffer, G_SIGNAL_MATCH_ID,
                                    g_signal_lookup("changed", GTK_TYPE_TEXT_BUFFER), 0, nullptr,
                                    nullptr, nullptr);
    gtk_text_buffer_set_text(buffer, "", 0);
}

void copy_plain_text(GtkTextViewClass* klass) {
    klass->copy_clipboard = [](GtkTextView* view) { copy_selection(view); };
    klass->cut_clipboard = [](GtkTextView* view) {
        if (copy_selection(view)) {
            GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
            gtk_text_buffer_delete_selection(buffer, TRUE, gtk_text_view_get_editable(view));
            gtk_text_view_scroll_mark_onscreen(view, gtk_text_buffer_get_insert(buffer));
        }
    };
}

// Without its link to the primary selection the buffer takes a selection back without asking for
// it, so that the entry keeps its own.
void select_entry(GtkWidget* entry, GtkTextView* view) {
    GtkTextBuffer* buffer = view != nullptr ? gtk_text_view_get_buffer(view) : nullptr; // borrowed
    if (buffer == nullptr || !gtk_text_buffer_get_has_selection(buffer) ||
        !gtk_widget_get_realized(GTK_WIDGET(view))) {
        gtk_editable_select_region(GTK_EDITABLE(entry), 0, -1);
        return;
    }
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(buffer, &at, gtk_text_buffer_get_insert(buffer));
    const int insert = gtk_text_iter_get_offset(&at);
    gtk_text_buffer_get_iter_at_mark(buffer, &at, gtk_text_buffer_get_selection_bound(buffer));
    const int bound = gtk_text_iter_get_offset(&at);
    GdkClipboard* primary = gtk_widget_get_primary_clipboard(GTK_WIDGET(view)); // borrowed
    // Only now, when the clipboard is the entry's: giving it back first sends word of that through
    // the X server, which would come after the entry took it, and end the entry's selection.
    gtk_editable_select_region(GTK_EDITABLE(entry), 0, -1);
    gtk_text_buffer_remove_selection_clipboard(buffer, primary);
    GtkTextIter from;
    GtkTextIter to;
    gtk_text_buffer_get_iter_at_offset(buffer, &from, insert);
    gtk_text_buffer_get_iter_at_offset(buffer, &to, bound);
    gtk_text_buffer_select_range(buffer, &from, &to);
    gtk_text_buffer_add_selection_clipboard(buffer, primary);
}

} // namespace vermilion::ui
