// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Moving lines up and down.

#include <string>

#include "flow/code_edit.h"
#include "flow/code_edit_step.h"

namespace vermilion {

// The lines are taken out whole, with the break behind them, and put in before or behind the
// neighbour. The last line of a text may have no break: it gets one for the time.
bool move_lines(EditedText& text, bool down) {
    const TextSelection selected = text.selection();
    const int first = text.line_of(selected.start());
    const int last = text.line_of(selected.end());
    const int start = text.line_start(first);
    const bool behind = last != first && text.starts_line(selected.end()); // nothing of the last
    if (down ? last == text.line_of(text.characters()) && !behind : start == 0) {
        return false;
    }
    int end = behind ? selected.end() : text.line_start(last + 1);
    const OneStep step(text);
    bool added = false;
    const auto add_break = [&] {
        text.replace(text.characters(), text.characters(), "\n");
        added = true;
    };
    if (end == text.characters() && (start == end || !text.starts_line(end))) {
        add_break();
        ++end;
    }
    const std::string lines = text.piece(start, end);
    text.replace(start, end, {});
    if (down && first == text.line_of(text.characters())) {
        add_break();
    }
    const int place = text.line_start(down ? first + 1 : first - 1);
    text.replace(place, place, lines);
    text.select({place + (end - start), place});
    const int size = text.characters();
    if (added && text.starts_line(size) && size > 0) {
        text.replace(size - 1, size, {});
    }
    return true;
}

} // namespace vermilion
