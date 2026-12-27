// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Two kinds of words together: GTK's, joined by "_", and everything between two blanks.

#include "ui/word_moves.h"

namespace vermilion::ui {

namespace {

constexpr auto kSearch =
    static_cast<GtkTextSearchFlags>(GTK_TEXT_SEARCH_VISIBLE_ONLY | GTK_TEXT_SEARCH_TEXT_ONLY);

bool blank(const GtkTextIter& at) {
    return g_unichar_isspace(gtk_text_iter_get_char(&at)) != FALSE;
}

// One place back; false at the start of the text.
bool before(const GtkTextIter& at, GtkTextIter* place) {
    *place = at;
    return gtk_text_iter_backward_visible_cursor_position(place) != FALSE;
}

// Between blanks: behind the run of other characters that `at` is in or that comes next.
void forward_run_end(GtkTextIter* at) {
    GtkTextIter place = *at;
    while (blank(place) && gtk_text_iter_forward_visible_cursor_position(&place) != FALSE) {
    }
    bool moved = false;
    while (gtk_text_iter_is_end(&place) == FALSE && !blank(place)) {
        moved = true;
        if (gtk_text_iter_forward_visible_cursor_position(&place) == FALSE) {
            break;
        }
    }
    if (moved) {
        *at = place;
    }
}

void backward_run_start(GtkTextIter* at) {
    GtkTextIter place = *at;
    GtkTextIter previous;
    while (before(place, &previous) && blank(previous)) {
        place = previous;
    }
    bool moved = false;
    while (before(place, &previous) && !blank(previous)) {
        place = previous;
        moved = true;
    }
    if (moved) {
        *at = place;
    }
}

bool starts_run(const GtkTextIter& at) {
    GtkTextIter previous;
    return gtk_text_iter_is_end(&at) == FALSE && !blank(at) &&
           (!before(at, &previous) || blank(previous));
}

bool ends_run(const GtkTextIter& at) {
    GtkTextIter previous;
    return before(at, &previous) && !blank(previous) &&
           (gtk_text_iter_is_end(&at) != FALSE || blank(at));
}

// GTK's words, and "_", as one: "one_two" and "__init__".
void forward_name_end(GtkTextIter* at) {
    GtkTextIter word = *at;
    const bool has_word = gtk_text_iter_forward_visible_word_end(&word) != FALSE;
    GtkTextIter line = *at;
    *at = gtk_text_iter_forward_search(at, "_", kSearch, nullptr, &line,
                                       has_word ? &word : nullptr) != FALSE
              ? line
              : word;
    for (;;) {
        if (gtk_text_iter_get_char(at) == '_') {
            if (gtk_text_iter_forward_visible_cursor_position(at) == FALSE) {
                return;
            }
        } else if (gtk_text_iter_starts_word(at) == FALSE ||
                   gtk_text_iter_forward_visible_word_end(at) == FALSE) {
            return;
        }
    }
}

void backward_name_start(GtkTextIter* at) {
    GtkTextIter word = *at;
    const bool has_word = gtk_text_iter_backward_visible_word_start(&word) != FALSE;
    GtkTextIter line = *at;
    *at = gtk_text_iter_backward_search(at, "_", kSearch, &line, nullptr,
                                        has_word ? &word : nullptr) != FALSE
              ? line
              : word;
    GtkTextIter previous;
    while (before(*at, &previous)) {
        if (gtk_text_iter_get_char(&previous) == '_') {
            *at = previous;
        } else if (gtk_text_iter_ends_word(at) == FALSE ||
                   gtk_text_iter_backward_visible_word_start(at) == FALSE) {
            return;
        }
    }
}

bool starts_name(const GtkTextIter& at) {
    const bool word = gtk_text_iter_starts_word(&at) != FALSE;
    const bool line = gtk_text_iter_get_char(&at) == '_';
    GtkTextIter previous;
    if (!before(at, &previous)) {
        return word || line;
    }
    const bool after_line = gtk_text_iter_get_char(&previous) == '_';
    return word ? !after_line : line && !after_line && gtk_text_iter_ends_word(&at) == FALSE;
}

bool ends_name(const GtkTextIter& at) {
    GtkTextIter previous;
    if (!before(at, &previous)) {
        return false;
    }
    const bool word = gtk_text_iter_ends_word(&at) != FALSE;
    const bool after_line = gtk_text_iter_get_char(&previous) == '_';
    if (gtk_text_iter_is_end(&at) != FALSE) {
        return word || after_line;
    }
    const bool line = gtk_text_iter_get_char(&at) == '_';
    return word ? !line : after_line && !line && gtk_text_iter_starts_word(&at) == FALSE;
}

// A place between a name and other signs both ends the one and starts the other.
bool starts_word(const GtkTextIter& at) {
    return starts_run(at) || starts_name(at) || (!ends_run(at) && ends_name(at));
}

bool ends_word(const GtkTextIter& at) {
    return ends_run(at) || ends_name(at) || (!starts_run(at) && starts_name(at));
}

bool inside_word(const GtkTextIter& at) {
    if (starts_word(at)) {
        return true;
    }
    GtkTextIter start = at;
    if (!backward_word_start(&start)) {
        return false;
    }
    GtkTextIter end = start;
    forward_word_end(&end);
    return gtk_text_iter_compare(&start, &at) <= 0 && gtk_text_iter_compare(&at, &end) < 0;
}

bool moved_on(const GtkTextIter& from, const GtkTextIter& at) {
    return gtk_text_iter_equal(&from, &at) == FALSE && gtk_text_iter_is_end(&at) == FALSE;
}

} // namespace

bool forward_word_end(GtkTextIter* at) {
    const GtkTextIter from = *at;
    GtkTextIter run = from;
    GtkTextIter name = from;
    forward_run_end(&run);
    forward_name_end(&name);
    if (gtk_text_iter_compare(&run, &name) < 0 || gtk_text_iter_equal(&from, &name) != FALSE) {
        *at = run; // no name in this run
    } else {
        GtkTextIter start = name;
        backward_name_start(&start);
        // Other signs before the name are a word of their own.
        *at = gtk_text_iter_compare(&start, &from) <= 0 || starts_run(start) ? name : start;
    }
    return moved_on(from, *at);
}

bool backward_word_start(GtkTextIter* at) {
    const GtkTextIter from = *at;
    GtkTextIter run = from;
    GtkTextIter name = from;
    backward_run_start(&run);
    backward_name_start(&name);
    if (gtk_text_iter_compare(&name, &run) < 0 || gtk_text_iter_equal(&from, &name) != FALSE) {
        *at = run;
    } else {
        GtkTextIter end = name;
        forward_name_end(&end);
        *at = gtk_text_iter_compare(&from, &end) <= 0 || ends_run(end) ? name : end;
    }
    return moved_on(from, *at);
}

bool forward_word_ends(GtkTextIter* at, int count) {
    const GtkTextIter from = *at;
    while (count-- > 0 && forward_word_end(at)) {
    }
    return moved_on(from, *at);
}

bool backward_word_starts(GtkTextIter* at, int count) {
    const GtkTextIter from = *at;
    while (count-- > 0 && backward_word_start(at)) {
    }
    return moved_on(from, *at);
}

void word_around(const GtkTextIter& at, GtkTextIter* start, GtkTextIter* end) {
    *start = at;
    *end = at;
    if (inside_word(at)) {
        if (!starts_word(at)) {
            backward_word_start(start);
        }
        if (!ends_word(at)) {
            forward_word_end(end);
        }
        return;
    }
    // The blanks: from the end of the word before to the start of the next, in this line.
    GtkTextIter place = at;
    if (backward_word_start(&place)) {
        forward_word_end(&place);
    }
    if (gtk_text_iter_get_line(&place) == gtk_text_iter_get_line(&at)) {
        *start = place;
    } else {
        gtk_text_iter_set_line_offset(start, 0);
    }
    place = at;
    if (!forward_word_end(&place)) {
        gtk_text_iter_forward_to_end(&place);
    }
    if (ends_word(place)) {
        backward_word_start(&place);
    }
    if (gtk_text_iter_get_line(&place) == gtk_text_iter_get_line(&at)) {
        *end = place;
    } else {
        gtk_text_iter_forward_to_line_end(end);
    }
}

} // namespace vermilion::ui
