// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Moving lines up and down.

#include "ui/code_edit.h"
#include "ui/gtkx/string.h"
#include "ui/kept_by_gtk.h"

namespace vermilion::ui {

namespace {

int line_of(const GtkTextIter& at) {
    return gtk_text_iter_get_line(&at);
}

// The line break that move_lines() had to add goes again, with a line that is empty now.
void drop_added_break(GtkTextBuffer* buffer) {
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(buffer, &end);
    GtkTextIter start = end;
    gtk_text_iter_set_line_offset(&start, 0);
    if (gtk_text_iter_ends_line(&start) != FALSE && gtk_text_iter_backward_line(&start) != FALSE) {
        if (gtk_text_iter_ends_line(&start) == FALSE) {
            gtk_text_iter_forward_to_line_end(&start);
        }
        gtk_text_buffer_delete(buffer, &start, &end);
    }
}

void insert_at(GtkTextBuffer* buffer, GtkTextIter* at, const std::string& text) {
    gtk_text_buffer_insert(buffer, at, text.data(), static_cast<int>(text.size()));
}

} // namespace

// The lines are taken out whole, with the break behind them, and put in before or behind the
// neighbour. The last line of a text may have no break: it gets one for the time.
void move_lines(GtkTextBuffer* buffer, bool down) {
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_selection_bounds(buffer, &start, &end);
    const int lines = gtk_text_buffer_get_line_count(buffer);
    const bool several = line_of(start) != line_of(end);
    const bool at_end =
        line_of(end) == lines - 1 && !(several && gtk_text_iter_starts_line(&end) != FALSE);
    gtk_text_iter_set_line_offset(&start, 0);
    if (down ? at_end : gtk_text_iter_is_start(&start) != FALSE) {
        return;
    }
    if (gtk_text_iter_starts_line(&end) == FALSE || !several) {
        gtk_text_iter_forward_line(&end);
    }
    const QuietSelection quiet(buffer);
    gtk_text_buffer_begin_user_action(buffer);
    const int first = line_of(start);
    bool added = false;
    if (gtk_text_iter_is_end(&end) != FALSE &&
        (line_of(start) == line_of(end) || gtk_text_iter_starts_line(&end) == FALSE)) {
        insert_at(buffer, &end, "\n");
        added = true;
        gtk_text_buffer_get_iter_at_line(buffer, &start, first);
    }
    const std::string text =
        gtkx::take_string(gtk_text_buffer_get_text(buffer, &start, &end, TRUE));
    gtk_text_buffer_delete(buffer, &start, &end);
    const int place = down ? first + 1 : first - 1;
    if (down && first == gtk_text_buffer_get_line_count(buffer) - 1) {
        gtk_text_buffer_get_end_iter(buffer, &end);
        insert_at(buffer, &end, "\n");
        added = true;
    }
    gtk_text_buffer_get_iter_at_line(buffer, &end, place);
    insert_at(buffer, &end, text);
    gtk_text_buffer_get_iter_at_line(buffer, &start, place);
    gtk_text_buffer_select_range(buffer, &start, &end);
    if (added) {
        drop_added_break(buffer);
    }
    gtk_text_buffer_end_user_action(buffer);
}

} // namespace vermilion::ui
