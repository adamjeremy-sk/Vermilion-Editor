// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Works out the edit of a choice.

#include "core/diff_choice.h"

#include <string>
#include <vector>

#include "core/text_lines.h"

namespace vermilion {

bool can_choose(const DiffChange& change, DiffChoice choice) {
    switch (choice) {
    case DiffChoice::UseLeft:
        return true;
    case DiffChoice::UseBoth:
        return change.a_begin != change.a_end && change.b_begin != change.b_end;
    case DiffChoice::KeepMine:
        return change.place != kNoPlace;
    }
    return false;
}

MergeEdit choice_edit(std::string_view left, std::string_view right, const DiffChange& change,
                      DiffChoice choice, bool passage) {
    const std::vector<std::size_t> starts = line_starts(left);
    MergeEdit edit;
    edit.begin = choice == DiffChoice::UseBoth ? change.b_end : change.b_begin;
    edit.end = change.b_end;
    edit.text = std::string(lines_of(left, starts, change.a_begin, change.a_end));
    const std::size_t right_lines = line_starts(right).size() - 1;
    if (!edit.text.empty() && edit.text.back() != '\n' && change.b_end < right_lines) {
        edit.text.push_back('\n'); // the left text ends here, the document goes on
    }
    if (passage && change.b_end == right_lines) {
        const bool ends = right.empty() || right.back() == '\n';
        if (!ends && !edit.text.empty() && edit.text.back() == '\n') {
            edit.text.pop_back();
        } else if (ends && !edit.text.empty() && edit.text.back() != '\n') {
            edit.text.push_back('\n');
        } else if (!ends && edit.text.empty() && edit.begin > 0 && edit.begin < edit.end) {
            // The last lines go: the one before them gives its end to what follows the passage.
            --edit.begin;
            edit.text =
                std::string(lines_of(right, line_starts(right), edit.begin, edit.begin + 1));
            edit.text.pop_back();
        }
    }
    if (choice == DiffChoice::UseBoth && !right.empty() && right.back() != '\n' &&
        change.b_end == right_lines) {
        edit.text.insert(edit.text.begin(), '\n'); // the document's last line has no end of its own
    }
    return edit;
}

} // namespace vermilion
