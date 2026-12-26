// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// An Undo or a Redo of a document's page: what it tells, and whether the text is the file's again.

#include <cstdint>
#include <string>

#include "core/file_hash.h"
#include "ui/editor_page.h"

namespace vermilion::ui {

namespace {

// GTK puts the cursor at every edit that an Undo takes back, and the view lays out that line each
// time to know where the cursor stands, and frees what it has laid out only when the main loop is
// idle: 289,000 edits took 5 GB, which stayed (LB-77). So the view does not follow the cursor while
// an Undo runs, and goes to it once at the end.
void follow_cursor(GtkTextView* view, bool follow) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
    const guint moved = g_signal_lookup("mark-set", GTK_TYPE_TEXT_BUFFER);
    const auto match = static_cast<GSignalMatchType>(G_SIGNAL_MATCH_ID | G_SIGNAL_MATCH_DATA);
    if (!follow) {
        g_signal_handlers_block_matched(buffer, match, moved, 0, nullptr, nullptr, view);
        return;
    }
    if (g_signal_handlers_unblock_matched(buffer, match, moved, 0, nullptr, nullptr, view) == 0) {
        return;
    }
    for (GtkTextMark* mark :
         {gtk_text_buffer_get_insert(buffer), gtk_text_buffer_get_selection_bound(buffer)}) {
        GtkTextIter at;
        gtk_text_buffer_get_iter_at_mark(buffer, &at, mark);
        gtk_text_buffer_move_mark(buffer, mark, &at); // tells of it, also when it is there
    }
}

} // namespace

// One Undo or Redo can be thousands of edits (a Replace All, a merge): they are told once.
void EditorPage::begin_history() {
    modified_before_history_ = gtk_text_buffer_get_modified(GTK_TEXT_BUFFER(buffer_)) != FALSE;
    in_history_.hold();
    follow_cursor(GTK_TEXT_VIEW(view_), false);
}

// The buffer's own flag cannot be believed after an Undo: GTK 4.14 keeps with each edit whether the
// text was modified then, and joins edits without regard to a save between them, so that text which
// an Undo brought back, and which no file holds, came out as saved and was closed without a
// question. The text itself decides.
void EditorPage::end_history() {
    follow_cursor(GTK_TEXT_VIEW(view_), true);
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_);
    // While a save writes, the text that the file will have is known only at its end (end_save()).
    const bool modified = in_no_file_ || writing() || !file_text_ || !text_is(*file_text_);
    gtk_text_buffer_set_modified(buffer, modified ? TRUE : FALSE);
    if (saving()) {
        modified_before_save_ = modified; // what end_save() compares with
    }
    const HeldEvents::Pending pending = in_history_.release();
    if (loading()) {
        return;
    }
    if (pending.edited) {
        callbacks_.edited();
    }
    if (modified != modified_before_history_) {
        callbacks_.modified(modified);
    }
    if (pending.cursor) {
        callbacks_.cursor();
    }
}

// After a good save: an edit made while the file was read back may have been undone since.
void EditorPage::settle_modified() {
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_);
    if (gtk_text_buffer_get_modified(buffer) != FALSE && file_text_ && text_is(*file_text_)) {
        gtk_text_buffer_set_modified(buffer, FALSE);
    }
}

// The view turns its Undo and Redo off when the history changes while it cannot be edited, as at
// the end of a Replace All, and does not turn them on again with the editing.
void EditorPage::allow_history() {
    GtkWidget* view = GTK_WIDGET(view_);
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_);
    const bool editable = gtk_text_view_get_editable(GTK_TEXT_VIEW(view_)) != FALSE;
    gtk_widget_action_set_enabled(view, "text.undo",
                                  editable && gtk_text_buffer_get_can_undo(buffer) != FALSE);
    gtk_widget_action_set_enabled(view, "text.redo",
                                  editable && gtk_text_buffer_get_can_redo(buffer) != FALSE);
}

EditorPage::TextMark EditorPage::text_mark() const {
    const std::string now = text();
    return TextMark{gtk_text_buffer_get_char_count(GTK_TEXT_BUFFER(buffer_)),
                    hash_bytes(now.data(), now.size())};
}

// The length is compared first: after most edits it is another, and a long text is not read again.
bool EditorPage::text_is(const TextMark& mark) const {
    return gtk_text_buffer_get_char_count(GTK_TEXT_BUFFER(buffer_)) == mark.characters &&
           text_mark() == mark;
}

} // namespace vermilion::ui
