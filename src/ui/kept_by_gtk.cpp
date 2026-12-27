// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// release_text(), copy_plain_text() and KeepSelection.

#include "ui/kept_by_gtk.h"

#include <memory>
#include <string>

#include "flow/spare_memory.h"
#include "gtkx/signal.h"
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
namespace {

// What was selected at the end of a step.
struct Selected {
    gtkx::ObjectPtr<GtkTextBuffer> buffer;
    int insert = 0;
    int bound = 0;
    int length = 0;
    bool moved = false;            // the cursor was put somewhere since, as GTK never does here
    gtkx::SignalConnection hears_; // of that
};

int offset_of(GtkTextBuffer* buffer, GtkTextMark* mark) {
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(buffer, &at, mark);
    return gtk_text_iter_get_offset(&at);
}

// `before`: what the text had given to the clipboard before the step. The X server's word is on its
// way already, and GTK hears it before anything of this priority runs.
void select_again_if_lost(GtkTextBuffer* buffer, GdkClipboard* primary,
                          GdkContentProvider* before) {
    GdkContentProvider* now = gdk_clipboard_get_content(primary); // borrowed
    if (now == nullptr || now == before || gtk_text_buffer_get_has_selection(buffer) == FALSE) {
        return;
    }
    auto selected = std::make_unique<Selected>();
    selected->buffer = gtkx::ObjectPtr<GtkTextBuffer>::ref(buffer);
    selected->insert = offset_of(buffer, gtk_text_buffer_get_insert(buffer));
    selected->bound = offset_of(buffer, gtk_text_buffer_get_selection_bound(buffer));
    selected->length = gtk_text_buffer_get_char_count(buffer);
    selected->hears_ = gtkx::connect<void(GtkTextBuffer*, GtkTextIter*, GtkTextMark*)>(
        buffer, "mark-set",
        [was = selected.get()](GtkTextBuffer* text, GtkTextIter*, GtkTextMark* mark) {
            was->moved = was->moved || mark == gtk_text_buffer_get_insert(text);
        });
    g_idle_add_full(
        G_PRIORITY_HIGH_IDLE,
        [](gpointer data) -> gboolean {
            const auto* was = static_cast<const Selected*>(data);
            GtkTextBuffer* text = was->buffer.get();
            if (!was->moved && gtk_text_buffer_get_has_selection(text) == FALSE &&
                gtk_text_buffer_get_char_count(text) == was->length &&
                offset_of(text, gtk_text_buffer_get_insert(text)) == was->insert) {
                GtkTextIter insert;
                GtkTextIter bound;
                gtk_text_buffer_get_iter_at_offset(text, &insert, was->insert);
                gtk_text_buffer_get_iter_at_offset(text, &bound, was->bound);
                gtk_text_buffer_select_range(text, &insert, &bound);
            }
            return G_SOURCE_REMOVE;
        },
        selected.release(),
        [](gpointer data) { std::unique_ptr<Selected>(static_cast<Selected*>(data)); });
}

} // namespace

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
    select_again_if_lost(buffer_, primary_, content_.get());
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

namespace {

// Tried once on a notebook that nobody sees: a GTK that has been mended keeps nothing, and one
// reference too many given back would end the program.
bool gtk_keeps_labels() {
    static const bool keeps = [] {
        auto notebook = gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_notebook_new());
        auto label = gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_label_new(""));
        gtk_notebook_append_page(GTK_NOTEBOOK(notebook.get()), gtk_label_new(""), label.get());
        gtk_notebook_remove_page(GTK_NOTEBOOK(notebook.get()), 0);
        const bool kept = G_OBJECT(label.get())->ref_count == 2; // ours, and the forgotten one
        if (kept) {
            g_object_unref(label.get());
        }
        return kept;
    }();
    return keeps;
}

void give_back(gpointer label) {
    if (gtk_keeps_labels()) {
        g_object_unref(label);
    }
    g_object_unref(label); // the one that was taken to find it again
}

} // namespace

void remove_page(GtkNotebook* notebook, int index) {
    GtkWidget* page = gtk_notebook_get_nth_page(notebook, index); // borrowed
    GtkWidget* label =
        page != nullptr ? gtk_notebook_get_tab_label(notebook, page) : nullptr; // borrowed
    if (label != nullptr) {
        g_object_ref(label);
    }
    gtk_notebook_remove_page(notebook, index);
    if (label != nullptr) {
        give_back(label);
    }
}

void free_label_with(GtkNotebook* notebook, int index) {
    GtkWidget* page = gtk_notebook_get_nth_page(notebook, index); // borrowed
    GtkWidget* label =
        page != nullptr ? gtk_notebook_get_tab_label(notebook, page) : nullptr; // borrowed
    if (label != nullptr) {
        const std::string key = "vermilion-label-" + std::to_string(index);
        // Given back when the notebook is no more, and with it every page.
        g_object_set_data_full(G_OBJECT(notebook), key.c_str(), g_object_ref(label), &give_back);
    }
}

} // namespace vermilion::ui
