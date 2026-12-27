// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// release_text(), copy_plain_text() and KeepSelection.

#include "ui/kept_by_gtk.h"

#include <memory>

#include "flow/spare_memory.h"
#include "ui/view_rows.h"

namespace vermilion::ui {

namespace {

// False, and the clipboard as it was, with nothing selected. Lines that a comparison has folded
// are not in view and not copied, as with GTK's own Copy.
bool copy_selection(GtkTextView* view) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
    GtkTextIter start;
    GtkTextIter end;
    if (!gtk_text_buffer_get_selection_bounds(buffer, &start, &end)) {
        return false;
    }
    const std::unique_ptr<char, decltype(&g_free)> text(
        gtk_text_buffer_get_text(buffer, &start, &end, FALSE), &g_free);
    gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(view)), text.get());
    return true;
}

} // namespace

void release_text(GtkTextBuffer* buffer) {
    text_goes(static_cast<std::uint64_t>(gtk_text_buffer_get_char_count(buffer)));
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

namespace {

void stop_word(GdkContentProvider* content, GdkClipboard* clipboard, bool stop) {
    const guint id = g_signal_lookup("content-changed", GDK_TYPE_CONTENT_PROVIDER);
    const auto match = static_cast<GSignalMatchType>(G_SIGNAL_MATCH_ID | G_SIGNAL_MATCH_DATA);
    (stop ? g_signal_handlers_block_matched
          : g_signal_handlers_unblock_matched)(content, match, id, 0, nullptr, nullptr, clipboard);
}

} // namespace

// The content that the clipboard has is not heard. The buffer keeps the clipboard: taken from it,
// GTK gives the selection up, and on X11 the news of that comes after it was taken again.
QuietSelection::QuietSelection(GtkTextBuffer* buffer) : buffer_(buffer) {
    const auto view = view_of(buffer);
    if (!view || gtk_widget_get_realized(GTK_WIDGET(view.get())) == FALSE) {
        return;
    }
    GdkClipboard* primary = gtk_widget_get_primary_clipboard(GTK_WIDGET(view.get())); // borrowed
    GdkContentProvider* content = gdk_clipboard_get_content(primary);                 // borrowed
    if (content != nullptr) {
        primary_ = primary;
        content_ = gtkx::ObjectPtr<GdkContentProvider>::ref(content);
        stop_word(content, primary, true);
    }
}

QuietSelection::~QuietSelection() {
    if (primary_ == nullptr) {
        return;
    }
    stop_word(content_.get(), primary_, false);
    if (gdk_clipboard_get_content(primary_) == content_.get() &&
        gtk_text_buffer_get_has_selection(buffer_) != FALSE) {
        gdk_content_provider_content_changed(content_.get());
    }
}

KeepSelection::KeepSelection(GtkTextView* view, GtkWidget* entry) : view_(view), entry_(entry) {
    GtkTextBuffer* buffer = view != nullptr ? gtk_text_view_get_buffer(view) : nullptr; // borrowed
    if (buffer == nullptr || !gtk_text_buffer_get_has_selection(buffer) ||
        !gtk_widget_get_realized(GTK_WIDGET(view))) {
        view_ = nullptr;
        return;
    }
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(buffer, &at, gtk_text_buffer_get_insert(buffer));
    insert_ = gtk_text_iter_get_offset(&at);
    gtk_text_buffer_get_iter_at_mark(buffer, &at, gtk_text_buffer_get_selection_bound(buffer));
    bound_ = gtk_text_iter_get_offset(&at);
}

// Without its link to the primary selection the buffer takes a selection back without asking for
// it, so that the entry keeps its own, and keeps it when the entry asks for the primary selection
// later: a window that is only now shown gets the focus after this. The link goes only here, when
// the entry may have the clipboard already: giving it back before sends word of that through the X
// server, which would come after the entry took it, and end the entry's selection.
KeepSelection::~KeepSelection() {
    if (view_ == nullptr) {
        return;
    }
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view_); // borrowed
    if (gtk_text_buffer_get_has_selection(buffer) &&
        *gtk_editable_get_text(GTK_EDITABLE(entry_)) == '\0') {
        return; // an empty entry takes nothing, and the selection can be pasted into it
    }
    GdkClipboard* primary = gtk_widget_get_primary_clipboard(GTK_WIDGET(view_)); // borrowed
    gtk_text_buffer_remove_selection_clipboard(buffer, primary);
    GtkTextIter from;
    GtkTextIter to;
    gtk_text_buffer_get_iter_at_offset(buffer, &from, insert_);
    gtk_text_buffer_get_iter_at_offset(buffer, &to, bound_);
    gtk_text_buffer_select_range(buffer, &from, &to);
    gtk_text_buffer_add_selection_clipboard(buffer, primary);
}

} // namespace vermilion::ui
