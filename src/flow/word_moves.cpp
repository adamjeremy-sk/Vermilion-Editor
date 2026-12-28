// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Two kinds of words together: those of the script, joined by "_", and everything between two
// blanks.

#include "flow/word_moves.h"

#include <algorithm>

namespace vermilion {

namespace {

// One place back; false at the start of the text.
bool before(TextWords& words, int at, int* place) {
    *place = at;
    return words.backward_cursor(place);
}

bool is_end(const TextWords& words, int at) {
    return at == words.text().characters();
}

// Between blanks: behind the run of other characters that `at` is in or that comes next.
void forward_run_end(TextWords& words, int* at) {
    int place = *at;
    while (words.blank(place) && words.forward_cursor(&place)) {
    }
    bool moved = false;
    while (!is_end(words, place) && !words.blank(place)) {
        moved = true;
        if (!words.forward_cursor(&place)) {
            break;
        }
    }
    if (moved) {
        *at = place;
    }
}

void backward_run_start(TextWords& words, int* at) {
    int place = *at;
    int previous = 0;
    while (before(words, place, &previous) && words.blank(previous)) {
        place = previous;
    }
    bool moved = false;
    while (before(words, place, &previous) && !words.blank(previous)) {
        place = previous;
        moved = true;
    }
    if (moved) {
        *at = place;
    }
}

bool starts_run(TextWords& words, int at) {
    int previous = 0;
    return !is_end(words, at) && !words.blank(at) &&
           (!before(words, at, &previous) || words.blank(previous));
}

bool ends_run(TextWords& words, int at) {
    int previous = 0;
    return before(words, at, &previous) && !words.blank(previous) &&
           (is_end(words, at) || words.blank(at));
}

// The words of the script, and "_", as one: "one_two" and "__init__".
void forward_name_end(TextWords& words, int* at) {
    int word = *at;
    const bool has_word = words.forward_visible_word_end(&word);
    int line = *at;
    *at = words.find(U'_', &line, has_word ? word : words.text().characters()) ? line : word;
    for (;;) {
        if (words.character(*at) == U'_') {
            if (!words.forward_cursor(at)) {
                return;
            }
        } else if (!words.starts_word(*at) || !words.forward_visible_word_end(at)) {
            return;
        }
    }
}

void backward_name_start(TextWords& words, int* at) {
    int word = *at;
    const bool has_word = words.backward_visible_word_start(&word);
    int line = *at;
    *at = words.find_back(U'_', &line, has_word ? word : 0) ? line : word;
    int previous = 0;
    while (before(words, *at, &previous)) {
        if (words.character(previous) == U'_') {
            *at = previous;
        } else if (!words.ends_word(*at) || !words.backward_visible_word_start(at)) {
            return;
        }
    }
}

bool starts_name(TextWords& words, int at) {
    const bool word = words.starts_word(at);
    const bool line = words.character(at) == U'_';
    int previous = 0;
    if (!before(words, at, &previous)) {
        return word || line;
    }
    const bool after_line = words.character(previous) == U'_';
    return word ? !after_line : line && !after_line && !words.ends_word(at);
}

bool ends_name(TextWords& words, int at) {
    int previous = 0;
    if (!before(words, at, &previous)) {
        return false;
    }
    const bool word = words.ends_word(at);
    const bool after_line = words.character(previous) == U'_';
    if (is_end(words, at)) {
        return word || after_line;
    }
    const bool line = words.character(at) == U'_';
    return word ? !line : after_line && !line && !words.starts_word(at);
}

// A place between a name and other signs both ends the one and starts the other.
bool starts_word(TextWords& words, int at) {
    return starts_run(words, at) || starts_name(words, at) ||
           (!ends_run(words, at) && ends_name(words, at));
}

bool ends_word(TextWords& words, int at) {
    return ends_run(words, at) || ends_name(words, at) ||
           (!starts_run(words, at) && starts_name(words, at));
}

bool inside_word(TextWords& words, int at) {
    if (starts_word(words, at)) {
        return true;
    }
    int start = at;
    if (!backward_word_start(words, &start)) {
        return false;
    }
    int end = start;
    forward_word_end(words, &end);
    return start <= at && at < end;
}

bool moved_on(TextWords& words, int from, int at) {
    return from != at && !is_end(words, at);
}

} // namespace

bool forward_word_end(TextWords& words, int* at) {
    const int from = *at;
    int run = from;
    int name = from;
    forward_run_end(words, &run);
    forward_name_end(words, &name);
    if (run < name || from == name) {
        *at = run; // no name in this run
    } else {
        int start = name;
        backward_name_start(words, &start);
        // Other signs before the name are a word of their own.
        *at = start <= from || starts_run(words, start) ? name : start;
    }
    return moved_on(words, from, *at);
}

bool backward_word_start(TextWords& words, int* at) {
    const int from = *at;
    int run = from;
    int name = from;
    backward_run_start(words, &run);
    backward_name_start(words, &name);
    if (name < run || from == name) {
        *at = run;
    } else {
        int end = name;
        forward_name_end(words, &end);
        *at = from <= end || ends_run(words, end) ? name : end;
    }
    return moved_on(words, from, *at);
}

bool forward_word_ends(TextWords& words, int* at, int count) {
    const int from = *at;
    while (count-- > 0 && forward_word_end(words, at)) {
    }
    return moved_on(words, from, *at);
}

bool backward_word_starts(TextWords& words, int* at, int count) {
    const int from = *at;
    while (count-- > 0 && backward_word_start(words, at)) {
    }
    return moved_on(words, from, *at);
}

int place_after_words(TextWords& words, int from, int count) {
    const EditedText& text = words.text();
    int at = from;
    if (count > 0 && !forward_word_ends(words, &at, count)) {
        const int last = text.line_of(text.characters());
        const auto end_of = [&text, last](int line) {
            return line < last ? text.line_start(line + 1) - 1 : text.characters();
        };
        const int line = text.line_of(at);
        return end_of(at == end_of(line) ? line + 1 : line);
    }
    if (count < 0 && !backward_word_starts(words, &at, -count)) {
        return text.line_start(text.line_of(at));
    }
    return at;
}

PlaceRange word_around(TextWords& words, int at) {
    PlaceRange found{at, at};
    if (inside_word(words, at)) {
        if (!starts_word(words, at)) {
            backward_word_start(words, &found.from);
        }
        if (!ends_word(words, at)) {
            forward_word_end(words, &found.to);
        }
        return found;
    }
    // The blanks: from the end of the word before to the start of the next, in this line.
    const EditedText& text = words.text();
    const int line = text.line_of(at);
    int place = at;
    if (backward_word_start(words, &place)) {
        forward_word_end(words, &place);
    }
    found.from = std::max(place, text.line_start(line));
    place = at;
    if (!forward_word_end(words, &place)) {
        place = text.characters();
    }
    if (ends_word(words, place)) {
        backward_word_start(words, &place);
    }
    found.to = text.line_of(place) == line ? place : text.line_start(line + 1) - 1;
    return found;
}

} // namespace vermilion
