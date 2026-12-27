// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Indenting, moving words and changing numbers, on a GtkTextBuffer.

#include "ui/code_edit.h"

#include <string>

#include "ui/gtkx/string.h"
#include "ui/kept_by_gtk.h"

namespace vermilion::ui {

namespace {

// Everything until its end is one step of Undo.
class OneStep {
public:
    explicit OneStep(GtkTextBuffer* buffer) : buffer_(buffer), quiet_(buffer) {
        gtk_text_buffer_begin_user_action(buffer_);
    }
    ~OneStep() { gtk_text_buffer_end_user_action(buffer_); }
    OneStep(const OneStep&) = delete;
    OneStep& operator=(const OneStep&) = delete;

private:
    GtkTextBuffer* buffer_;
    QuietSelection quiet_; // its end comes after the step's
};

// A place that stays with its text; with `left`, before what is inserted at it.
class Keep {
public:
    Keep(GtkTextBuffer* buffer, const GtkTextIter& at, bool left)
        : buffer_(buffer),
          mark_(gtk_text_buffer_create_mark(buffer, nullptr, &at, left ? TRUE : FALSE)) {}
    ~Keep() { gtk_text_buffer_delete_mark(buffer_, mark_); }
    Keep(const Keep&) = delete;
    Keep& operator=(const Keep&) = delete;

    GtkTextIter at() const {
        GtkTextIter at;
        gtk_text_buffer_get_iter_at_mark(buffer_, &at, mark_);
        return at;
    }

private:
    GtkTextBuffer* buffer_;
    GtkTextMark* mark_; // the buffer's
};

GtkTextIter cursor_of(GtkTextBuffer* buffer) {
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(buffer, &at, gtk_text_buffer_get_insert(buffer));
    return at;
}

std::string text_between(GtkTextBuffer* buffer, const GtkTextIter& start, const GtkTextIter& end) {
    return gtkx::take_string(gtk_text_buffer_get_text(buffer, &start, &end, TRUE));
}

void put(GtkTextBuffer* buffer, GtkTextIter* at, const std::string& text) {
    gtk_text_buffer_insert(buffer, at, text.data(), static_cast<int>(text.size()));
}

bool blank_in_line(const GtkTextIter& at) {
    return gtk_text_iter_ends_line(&at) == FALSE &&
           g_unichar_isspace(gtk_text_iter_get_char(&at)) != FALSE;
}

// The end of the blanks that the line of `at` begins with.
GtkTextIter end_of_indent(const GtkTextIter& at) {
    GtkTextIter end = at;
    gtk_text_iter_set_line_offset(&end, 0);
    while (blank_in_line(end)) {
        gtk_text_iter_forward_char(&end);
    }
    return end;
}

// Runs `edit` for each line of the selection; a line that is only touched at its start is left
// out. The selection moves with its text, and one from the start of a line still starts there:
// otherwise the next Tab would find less than the line selected, and put a tab in the place of it.
// It is never let go: on X11 what is selected belongs to
// one program at a time, and the news that it was given up comes after it was taken again.
template <typename Edit>
void for_selected_lines(GtkTextBuffer* buffer, const Edit& edit) {
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_selection_bounds(buffer, &start, &end);
    const bool whole =
        gtk_text_iter_starts_line(&start) != FALSE && gtk_text_iter_equal(&start, &end) == FALSE;
    const int first = gtk_text_iter_get_line(&start);
    int last = gtk_text_iter_get_line(&end);
    if (last > first && gtk_text_iter_get_visible_line_offset(&end) == 0) {
        --last;
    }
    const OneStep step(buffer);
    for (int line = first; line <= last; ++line) {
        GtkTextIter at;
        gtk_text_buffer_get_iter_at_line(buffer, &at, line);
        edit(&at);
    }
    if (whole) {
        gtk_text_buffer_get_iter_at_line(buffer, &start, first);
        GtkTextIter cursor = cursor_of(buffer);
        gtk_text_buffer_get_iter_at_mark(buffer, &end, gtk_text_buffer_get_selection_bound(buffer));
        gtk_text_buffer_move_mark(buffer,
                                  gtk_text_iter_compare(&cursor, &end) < 0
                                      ? gtk_text_buffer_get_insert(buffer)
                                      : gtk_text_buffer_get_selection_bound(buffer),
                                  &start);
    }
}

} // namespace

int visual_column(const GtkTextIter& at, int tab_width) {
    int column = 0;
    GtkTextIter place = at;
    gtk_text_iter_set_line_offset(&place, 0);
    while (gtk_text_iter_equal(&place, &at) == FALSE) {
        column += gtk_text_iter_get_char(&place) == '\t' ? tab_width - column % tab_width : 1;
        if (gtk_text_iter_forward_char(&place) == FALSE) {
            break;
        }
    }
    return column;
}

// The new blanks go behind the tabs that are there. Where tabs are wanted, the spaces that follow
// those are made tabs too as far as they fill one.
void indent_lines(GtkTextBuffer* buffer, const IndentUnit& unit) {
    for_selected_lines(buffer, [&](GtkTextIter* at) {
        if (gtk_text_iter_ends_line(at) != FALSE) {
            return;
        }
        while (gtk_text_iter_get_char(at) == '\t') {
            gtk_text_iter_forward_char(at);
        }
        if (unit.spaces) {
            put(buffer, at, std::string(static_cast<std::size_t>(unit.tab_width), ' '));
            return;
        }
        GtkTextIter end = *at;
        int spaces = 0;
        while (spaces < unit.tab_width && gtk_text_iter_get_char(&end) == ' ') {
            ++spaces;
            gtk_text_iter_forward_char(&end);
        }
        if (spaces > 0) {
            gtk_text_buffer_delete(buffer, at, &end);
        }
        put(buffer, at,
            std::string(static_cast<std::size_t>(1 + spaces / unit.tab_width), '\t') +
                std::string(static_cast<std::size_t>(spaces % unit.tab_width), ' '));
    });
}

void unindent_lines(GtkTextBuffer* buffer, const IndentUnit& unit) {
    for_selected_lines(buffer, [&](GtkTextIter* at) {
        GtkTextIter end = *at;
        int column = 0;
        while (column < unit.tab_width && gtk_text_iter_ends_line(&end) == FALSE) {
            const gunichar c = gtk_text_iter_get_char(&end);
            if (c != '\t' && c != ' ') {
                break;
            }
            column += c == '\t' ? unit.tab_width - column % unit.tab_width : 1;
            gtk_text_iter_forward_char(&end);
        }
        if (gtk_text_iter_equal(at, &end) == FALSE) {
            gtk_text_buffer_delete(buffer, at, &end);
        }
    });
}

void insert_indent(GtkTextBuffer* buffer, const IndentUnit& unit) {
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_selection_bounds(buffer, &start, &end); // both the cursor without one
    std::string text = "\t";
    if (unit.spaces) {
        const int column = visual_column(start, unit.tab_width);
        text.assign(static_cast<std::size_t>(unit.tab_width - column % unit.tab_width), ' ');
    }
    const OneStep step(buffer);
    gtk_text_buffer_delete(buffer, &start, &end);
    put(buffer, &start, text);
}

// Two steps, as they always were: Undo first takes the blanks back, then the line break.
void break_line_with_indent(GtkTextBuffer* buffer) {
    {
        const OneStep step(buffer);
        GtkTextIter at = cursor_of(buffer);
        put(buffer, &at, "\n");
    }
    const OneStep step(buffer);
    GtkTextIter start = cursor_of(buffer);
    GtkTextIter end = start;
    while (blank_in_line(end)) { // those behind the cursor go: the new ones take their place
        gtk_text_iter_forward_char(&end);
    }
    if (gtk_text_iter_equal(&start, &end) == FALSE) {
        gtk_text_buffer_delete(buffer, &start, &end);
    }
    const int line = gtk_text_iter_get_line(&start);
    if (line > 0) {
        GtkTextIter from;
        gtk_text_buffer_get_iter_at_line(buffer, &from, line - 1);
        const GtkTextIter to = end_of_indent(from);
        put(buffer, &start, gtkx::take_string(gtk_text_iter_get_slice(&from, &to)));
    }
}

bool delete_back_to_line_start(GtkTextBuffer* buffer, bool editable) {
    GtkTextIter start;
    GtkTextIter end;
    if (gtk_text_buffer_get_selection_bounds(buffer, &start, &end) != FALSE) {
        return false;
    }
    if (gtk_text_iter_starts_line(&start) != FALSE && gtk_text_iter_get_line(&start) > 0) {
        gtk_text_iter_backward_cursor_position(&start);
    } else {
        const GtkTextIter indent = end_of_indent(start);
        if (gtk_text_iter_compare(&start, &indent) > 0) {
            return false;
        }
        gtk_text_iter_set_line_offset(&start, 0);
    }
    gtk_text_buffer_delete_interactive(buffer, &start, &end, editable ? TRUE : FALSE);
    return true;
}

void move_word(GtkTextBuffer* buffer, int step) {
    GtkTextIter start;
    GtkTextIter end;
    if (gtk_text_buffer_get_selection_bounds(buffer, &start, &end) == FALSE) {
        if (gtk_text_iter_starts_word(&start) == FALSE) {
            if (gtk_text_iter_inside_word(&start) == FALSE &&
                gtk_text_iter_ends_word(&start) == FALSE) {
                return;
            }
            gtk_text_iter_backward_word_start(&start);
        }
        end = start;
        if (gtk_text_iter_starts_word(&start) == FALSE) {
            return;
        }
        if (gtk_text_iter_ends_word(&end) == FALSE &&
            gtk_text_iter_forward_word_end(&end) == FALSE) {
            gtk_text_iter_forward_to_end(&end);
        }
        if (gtk_text_iter_ends_word(&end) == FALSE) {
            return;
        }
    }
    GtkTextIter other = step > 0 ? end : start;
    GtkTextIter other_end = other;
    if (step > 0) {
        if (gtk_text_iter_forward_word_ends(&other_end, step) == FALSE) {
            gtk_text_iter_forward_to_end(&other_end);
        }
        if (gtk_text_iter_ends_word(&other_end) == FALSE ||
            gtk_text_iter_equal(&other_end, &end) != FALSE) {
            return;
        }
        other = other_end;
        if (gtk_text_iter_backward_word_start(&other) == FALSE) {
            return;
        }
    } else {
        if (gtk_text_iter_backward_word_starts(&other, -step) == FALSE) {
            return;
        }
        other_end = other;
        if (gtk_text_iter_forward_word_end(&other_end) == FALSE) {
            return;
        }
    }
    if (gtk_text_iter_in_range(&other, &start, &end) != FALSE ||
        (gtk_text_iter_equal(&start, &other_end) == FALSE &&
         gtk_text_iter_in_range(&other_end, &start, &end) != FALSE)) {
        return; // the selection reaches into the other word
    }
    const std::string own = text_between(buffer, start, end);
    const std::string others = text_between(buffer, other, other_end);
    const OneStep one(buffer);
    const Keep from(buffer, other, step < 0);
    const Keep to(buffer, other_end, step < 0);
    gtk_text_buffer_delete(buffer, &start, &end);
    put(buffer, &start, others);
    other = from.at();
    other_end = to.at();
    gtk_text_buffer_delete(buffer, &other, &other_end);
    put(buffer, &other, own);
    other_end = other;
    other = from.at();
    gtk_text_buffer_select_range(buffer, &other, &other_end);
}

void change_number(GtkTextBuffer* buffer, int step) {
    GtkTextIter start;
    GtkTextIter end;
    if (gtk_text_buffer_get_selection_bounds(buffer, &start, &end) == FALSE) {
        if (gtk_text_iter_starts_word(&start) == FALSE) {
            gtk_text_iter_backward_word_start(&start);
            GtkTextIter sign = start;
            if (gtk_text_iter_backward_char(&sign) != FALSE &&
                gtk_text_iter_get_char(&sign) == '-') {
                start = sign;
            }
        }
        if (gtk_text_iter_ends_word(&end) == FALSE) {
            gtk_text_iter_forward_word_end(&end);
        }
    }
    const std::string text =
        gtkx::take_string(gtk_text_buffer_get_text(buffer, &start, &end, FALSE));
    char* after = nullptr;
    const gint64 number = g_ascii_strtoll(text.c_str(), &after, 10);
    if (text.empty() || after != text.c_str() + text.size()) {
        return;
    }
    // Around the ends of what a number can hold.
    const auto sum = static_cast<gint64>(static_cast<guint64>(number) + static_cast<guint64>(step));
    const OneStep one(buffer);
    gtk_text_buffer_delete(buffer, &start, &end);
    put(buffer, &start, std::to_string(sum));
}

} // namespace vermilion::ui
