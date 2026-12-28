// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Indenting, moving words and changing numbers.

#include "flow/code_edit.h"

#include <glib.h>

#include <algorithm>
#include <cstdint>
#include <string>

#include "flow/code_edit_step.h"

namespace vermilion {

namespace {

// What a line is read in: hardly one begins with more blanks.
constexpr int kReadAtOnce = 64;

struct Run {
    std::string text;
    gunichar next = '\n'; // what follows it, or this at the end of the text
};

// The characters from `from` on for as long as `wanted` wants them: it is to want no line break.
template <typename Wanted>
Run run_of(const EditedText& text, int from, const Wanted& wanted) {
    Run run;
    const int last = text.characters();
    while (from < last) {
        const int to = std::min(from + kReadAtOnce, last);
        const std::string piece = text.piece(from, to);
        const char* const end = piece.data() + piece.size();
        const char* at = piece.data();
        while (at < end && wanted(g_utf8_get_char(at))) {
            at = g_utf8_next_char(at);
        }
        run.text.append(piece.data(), at);
        if (at < end) {
            run.next = g_utf8_get_char(at);
            break;
        }
        from = to;
    }
    return run;
}

bool ends_line(gunichar c) {
    return c == '\n' || c == '\r' || c == 0x2029;
}

std::string blanks_at(const EditedText& text, int from) {
    return run_of(text, from,
                  [](gunichar c) { return !ends_line(c) && g_unichar_isspace(c) != FALSE; })
        .text;
}

int length(const std::string& text) {
    return static_cast<int>(g_utf8_strlen(text.data(), static_cast<gssize>(text.size())));
}

std::string repeated(int count, char c) {
    return std::string(static_cast<std::size_t>(count), c);
}

// Runs `edit` for the start of each line of the selection; a line that is only touched at its start
// is left out. The selection moves with its text, and one from the start of a line still starts
// there: otherwise the next Tab would find less than the line selected, and put a tab in the place
// of it. It is never let go: on X11 what is selected belongs to one program at a time, and the news
// that it was given up comes after it was taken again.
template <typename Edit>
void for_selected_lines(EditedText& text, const Edit& edit) {
    const TextSelection selected = text.selection();
    const bool whole = !selected.empty() && text.starts_line(selected.start());
    const int first = text.line_of(selected.start());
    int last = text.line_of(selected.end());
    if (last > first && text.starts_line(selected.end())) {
        --last;
    }
    const OneStep step(text);
    for (int line = first; line <= last; ++line) {
        edit(text.line_start(line));
    }
    if (whole) {
        TextSelection now = text.selection();
        (now.cursor < now.anchor ? now.cursor : now.anchor) = text.line_start(first);
        text.select(now);
    }
}

} // namespace

int visual_column(const EditedText& text, int at, int tab_width) {
    int column = 0;
    const std::string before = text.piece(text.line_start(text.line_of(at)), at);
    const char* const end = before.data() + before.size();
    for (const char* c = before.data(); c < end; c = g_utf8_next_char(c)) {
        column += *c == '\t' ? tab_width - column % tab_width : 1;
    }
    return column;
}

// The new blanks go behind the tabs that are there. Where tabs are wanted, the spaces that follow
// those are made tabs too as far as they fill one.
void indent_lines(EditedText& text, const IndentUnit& unit) {
    for_selected_lines(text, [&](int start) {
        const Run run = run_of(text, start, [](gunichar c) { return c == '\t' || c == ' '; });
        const std::string& blanks = run.text;
        if (blanks.empty() && ends_line(run.next)) {
            return;
        }
        const std::size_t tabs = std::min(blanks.find_first_not_of('\t'), blanks.size());
        const int at = start + static_cast<int>(tabs);
        if (unit.spaces) {
            text.replace(at, at, repeated(unit.tab_width, ' '));
            return;
        }
        const std::size_t behind = std::min(blanks.find_first_not_of(' ', tabs), blanks.size());
        const int spaces = std::min(static_cast<int>(behind - tabs), unit.tab_width);
        text.replace(at, at + spaces,
                     repeated(1 + spaces / unit.tab_width, '\t') +
                         repeated(spaces % unit.tab_width, ' '));
    });
}

void unindent_lines(EditedText& text, const IndentUnit& unit) {
    for_selected_lines(text, [&](int start) {
        int column = 0;
        const std::string blanks = run_of(text, start, [&](gunichar c) {
                                       if (column >= unit.tab_width || (c != '\t' && c != ' ')) {
                                           return false;
                                       }
                                       column +=
                                           c == '\t' ? unit.tab_width - column % unit.tab_width : 1;
                                       return true;
                                   }).text;
        if (!blanks.empty()) {
            text.replace(start, start + static_cast<int>(blanks.size()), {});
        }
    });
}

void insert_indent(EditedText& text, const IndentUnit& unit) {
    const TextSelection selected = text.selection();
    std::string indent = "\t";
    if (unit.spaces) {
        const int column = visual_column(text, selected.start(), unit.tab_width);
        indent = repeated(unit.tab_width - column % unit.tab_width, ' ');
    }
    const OneStep step(text);
    text.replace(selected.start(), selected.end(), indent);
}

// Two steps, as they always were: Undo first takes the blanks back, then the line break.
void break_line_with_indent(EditedText& text) {
    {
        const OneStep step(text);
        const int at = text.selection().cursor;
        text.replace(at, at, "\n");
    }
    const OneStep step(text);
    const int start = text.selection().cursor;
    // The blanks behind the cursor go: the new ones take their place.
    const int end = start + length(blanks_at(text, start));
    const std::string indent = blanks_at(text, text.line_start(text.line_of(start) - 1));
    if (end > start || !indent.empty()) {
        text.replace(start, end, indent);
    }
}

bool delete_back_to_line_start(EditedText& text, bool editable) {
    const TextSelection cursor = text.selection();
    if (!cursor.empty()) {
        return false;
    }
    const int end = cursor.cursor;
    int start = text.line_start(text.line_of(end));
    if (start == end && start > 0) {
        --start;
    } else if (end > start + length(blanks_at(text, start))) {
        return false;
    }
    if (editable && start < end) {
        const OneStep step(text);
        text.replace(start, end, {});
    }
    return true;
}

void move_word(TextWords& words, bool forward) {
    EditedText& text = words.text();
    int start = text.selection().start();
    int end = text.selection().end();
    if (start == end) {
        if (!words.starts_word(start)) {
            if (!words.inside_word(start) && !words.ends_word(start)) {
                return;
            }
            words.backward_word_start(&start);
        }
        end = start;
        if (!words.starts_word(start)) {
            return;
        }
        if (!words.ends_word(end) && !words.forward_word_end(&end)) {
            end = text.characters();
        }
        if (!words.ends_word(end)) {
            return;
        }
    }
    int other = forward ? end : start;
    int other_end = other;
    if (forward) {
        if (!words.forward_word_end(&other_end)) {
            other_end = text.characters();
        }
        if (!words.ends_word(other_end) || other_end == end) {
            return;
        }
        other = other_end;
        if (!words.backward_word_start(&other)) {
            return;
        }
    } else {
        if (!words.backward_word_start(&other)) {
            return;
        }
        other_end = other;
        if (!words.forward_word_end(&other_end)) {
            return;
        }
    }
    if (other < end && other_end > start) {
        return; // the selection reaches into the other word
    }
    const std::string own = text.piece(start, end);
    const std::string others = text.piece(other, other_end);
    const OneStep one(text);
    text.replace(start, end, others);
    const int moved = forward ? (other_end - other) - (end - start) : 0;
    text.replace(other + moved, other_end + moved, own);
    const int own_end = other + moved + (end - start);
    text.select(forward ? TextSelection{own_end, own_end} : TextSelection{own_end, other});
}

void change_number(TextWords& words, int step) {
    EditedText& text = words.text();
    int start = text.selection().start();
    int end = text.selection().end();
    if (start == end) {
        if (!words.starts_word(start)) {
            words.backward_word_start(&start);
            if (start > 0 && words.character(start - 1) == U'-') {
                --start;
            }
        }
        if (!words.ends_word(end)) {
            words.forward_word_end(&end);
        }
    }
    const std::string number = text.piece(start, end);
    char* after = nullptr;
    const gint64 value = g_ascii_strtoll(number.c_str(), &after, 10);
    if (number.empty() || after != number.c_str() + number.size()) {
        return;
    }
    // Around the ends of what a number can hold.
    const auto sum =
        static_cast<gint64>(static_cast<std::uint64_t>(value) + static_cast<std::uint64_t>(step));
    const OneStep one(text);
    text.replace(start, end, std::to_string(sum));
}

} // namespace vermilion
