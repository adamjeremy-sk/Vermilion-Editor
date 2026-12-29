// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Indenting, moving words and changing numbers.

#include "flow/code_edit.h"

#include <glib.h>

#include <algorithm>
#include <cstdlib>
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

// What to change at the start of a line.
struct LineEdit {
    int at = 0; // characters from its start
    int removed = 0;
    std::string added;
};

// The lines from `first` up to `last` in blocks: to make a new text for each of millions of lines
// took most of a minute. Whoever follows the text is told of each line all the same. `edit` is
// asked with the blanks at a line's start and what follows them.
template <typename Edit>
void edit_in_blocks(EditedText& text, int first, int last, const Edit& edit) {
    constexpr int kBlock = 2000; // lines
    for (int line = first; line < last; line += kBlock) {
        const int start = text.line_start(line);
        const int end = text.line_start(std::min(line + kBlock, last)); // the start of a line
        const std::string before = text.piece(start, end);
        std::vector<TextChange> parts;
        int here = start; // where the line begins, those before it changed already
        std::string after;
        after.reserve(before.size() + before.size() / 4);
        for (std::size_t at = 0; at < before.size();) {
            const std::size_t stop = std::min(before.find('\n', at), before.size() - 1) + 1;
            const std::size_t blank = std::min(before.find_first_not_of("\t ", at), stop);
            const gunichar next = blank < stop ? g_utf8_get_char(before.data() + blank) : '\n';
            const LineEdit made = edit(before.substr(at, blank - at), next);
            const std::size_t place = at + static_cast<std::size_t>(made.at); // blanks are bytes
            after.append(before, at, place - at);
            after += made.added;
            const std::size_t behind = place + static_cast<std::size_t>(made.removed);
            after.append(before, behind, stop - behind);
            const int added = static_cast<int>(made.added.size());
            if (made.removed > 0 || added > 0) {
                parts.push_back({here + made.at, made.removed, added});
            }
            here += static_cast<int>(
                        g_utf8_strlen(before.data() + at, static_cast<gssize>(stop - at))) +
                    added - made.removed;
            at = stop;
        }
        text.replace_parts(start, end, after, parts);
    }
}

// Runs `edit` for each line of the selection; a line that is only touched at its start is left out.
// The selection moves with its text, and one from the start of a line still starts there: otherwise
// the next Tab would find less than the line selected, and put a tab in the place of it. It is
// never let go: on X11 what is selected belongs to one program at a time, and the news that it was
// given up comes after it was taken again.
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
    const auto one = [&](int line) {
        const int start = text.line_start(line);
        const Run run = run_of(text, start, [](gunichar c) { return c == '\t' || c == ' '; });
        const LineEdit made = edit(run.text, run.next);
        if (made.removed > 0 || !made.added.empty()) {
            text.replace(start + made.at, start + made.at + made.removed, made.added);
        }
    };
    // The ends of the selection are in the first and the last line and move with their text.
    constexpr int kMany = 20000;
    const bool many = last - first > kMany;
    for (int line = first; line <= (many ? first : last); ++line) {
        one(line);
    }
    if (many) {
        edit_in_blocks(text, first + 1, last, edit);
        one(last);
    }
    if (whole) {
        TextSelection now = text.selection();
        (now.cursor < now.anchor ? now.cursor : now.anchor) = text.line_start(first);
        text.select(now);
    }
}

bool is_digit(char32_t c) {
    return c >= U'0' && c <= U'9';
}

// Whether a minus behind the character at a place takes away or joins, as in `a-1` and in a date,
// and is no sign.
bool ends_value(TextWords& words, int at) {
    const char32_t c = words.character(at);
    return g_unichar_isalnum(c) != FALSE || c == U'_' || c == U')' || c == U']';
}

// A whole number plus `step`, however many digits it has; empty for anything else. One that is
// filled up with zeros keeps its width.
std::string number_plus(const std::string& number, int step) {
    const std::size_t sign = std::min(number.find_first_not_of("\t "), number.size());
    const bool minus = number[sign] == '-'; // the end is a 0
    const std::size_t first = sign + (minus || number[sign] == '+' ? 1 : 0);
    std::string digits = number.substr(first);
    if (digits.empty() || digits.find_first_not_of("0123456789") != std::string::npos) {
        return {};
    }
    const std::size_t width = digits[0] == '0' ? digits.size() : 1;
    digits.erase(0, std::min(digits.find_first_not_of('0'), digits.size()));
    // Away from 0 both are added; towards it, one is taken from the other.
    const bool away = minus == (step < 0) || digits.empty();
    bool below = digits.empty() ? step < 0 : minus;
    int carry = std::abs(step);
    if (!away && digits.size() < 10 && std::stoi(digits) < carry) {
        digits = std::to_string(carry - std::stoi(digits));
        below = !minus;
        carry = 0;
    }
    for (std::size_t i = digits.size(); i > 0 && carry != 0; --i) {
        const int sum = digits[i - 1] - '0' + (away ? carry : -carry);
        const int digit = (sum % 10 + 10) % 10;
        digits[i - 1] = static_cast<char>('0' + digit);
        carry = away ? sum / 10 : (digit - sum) / 10;
    }
    if (carry != 0) {
        digits.insert(0, std::to_string(carry));
    }
    digits.erase(0, std::min(digits.find_first_not_of('0'), digits.size()));
    below = below && !digits.empty();
    digits.insert(0, digits.size() < width ? width - digits.size() : 0, '0');
    const std::string plus = !minus && !below && first > sign ? "+" : "";
    return number.substr(0, sign) + (below ? "-" : plus) + digits;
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
    for_selected_lines(text, [&](const std::string& blanks, gunichar next) {
        if (blanks.empty() && ends_line(next)) {
            return LineEdit{};
        }
        const std::size_t tabs = std::min(blanks.find_first_not_of('\t'), blanks.size());
        const int at = static_cast<int>(tabs);
        if (unit.spaces) {
            return LineEdit{at, 0, repeated(unit.tab_width, ' ')};
        }
        const std::size_t behind = std::min(blanks.find_first_not_of(' ', tabs), blanks.size());
        const int spaces = std::min(static_cast<int>(behind - tabs), unit.tab_width);
        return LineEdit{at, spaces,
                        repeated(1 + spaces / unit.tab_width, '\t') +
                            repeated(spaces % unit.tab_width, ' ')};
    });
}

void unindent_lines(EditedText& text, const IndentUnit& unit) {
    for_selected_lines(text, [&](const std::string& blanks, gunichar /*next*/) {
        int column = 0;
        int count = 0;
        for (const char c : blanks) {
            if (column >= unit.tab_width) {
                break;
            }
            column += c == '\t' ? unit.tab_width - column % unit.tab_width : 1;
            ++count;
        }
        return LineEdit{0, count, {}};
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

// Two steps, as they always were: Undo first takes the blanks back, then the line break. Only what
// is selected goes: blanks behind the cursor are text, the levels of a Python block among them. So
// a line that is broken within its first blanks begins with those before the cursor, and the ones
// behind it make them as many as they were.
void break_line_with_indent(EditedText& text) {
    const TextSelection selected = text.selection();
    const int at = selected.start();
    const int line = text.line_start(text.line_of(at));
    const Run before = run_of(text, line, [](gunichar c) { return c == '\t' || c == ' '; });
    const std::string indent = before.text.substr(0, static_cast<std::size_t>(at - line));
    {
        const OneStep step(text);
        text.replace(at, selected.end(), "\n");
    }
    if (!indent.empty()) {
        const OneStep step(text);
        const int start = text.selection().cursor;
        text.replace(start, start, indent);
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
        if (words.character(start) == U'-' && is_digit(words.character(start + 1))) {
            ++start; // in front of the sign
        }
        end = start;
        if (!words.starts_word(start)) {
            words.backward_word_start(&start);
        }
        if (is_digit(words.character(start)) && start > 0 && words.character(start - 1) == U'-' &&
            !(start > 1 && ends_value(words, start - 2))) {
            --start;
        }
        if (!words.ends_word(end)) {
            words.forward_word_end(&end);
        }
    }
    const std::string changed = number_plus(text.piece(start, end), step);
    if (!changed.empty()) {
        const OneStep one(text);
        text.replace(start, end, changed);
    }
}

} // namespace vermilion
