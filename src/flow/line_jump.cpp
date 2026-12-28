// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Go to Line without a window: counting the lines of a text and moving the cursor to a line.

#include "flow/line_jump.h"

#include <cstdint>
#include <optional>
#include <string>

#include "core/goto_column.h"
#include "core/goto_line.h"
#include "core/translate.h"

namespace vermilion {

std::uint64_t line_count_of(const EditedText& text) {
    return static_cast<std::uint64_t>(text.line_of(text.characters())) + 1;
}

std::string range_text_of(const EditedText& text) {
    return goto_range_text(line_count_of(text));
}

std::uint64_t current_line_of(const EditedText& text) {
    return static_cast<std::uint64_t>(text.line_of(text.selection().cursor)) + 1;
}

JumpResult jump_to_line(EditedText& text, unsigned tab_width, const std::string& typed) {
    const std::optional<GotoRequest> request = parse_goto(typed);
    if (!request.has_value()) {
        return {JumpKind::Invalid, tr(kJumpHint)};
    }
    const std::uint64_t lines = line_count_of(text);
    const GotoTarget target = resolve_goto(*request, lines);
    const auto line = static_cast<int>(target.line - 1);
    int place = text.line_start(line);
    if (target.column > 0) {
        const int end = target.line < lines ? text.line_start(line + 1) - 1 : text.characters();
        place +=
            static_cast<int>(goto_column_offset(text.piece(place, end), tab_width, target.column));
    }
    text.select({place, place});
    if (target.past_end) {
        return {JumpKind::PastEnd, goto_past_end_message(*request, target.line)};
    }
    return {JumpKind::Jumped, {}};
}

} // namespace vermilion
