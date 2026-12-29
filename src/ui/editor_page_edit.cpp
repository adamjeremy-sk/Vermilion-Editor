// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The commands of the Edit menu that EditorPage carries out itself.

#include "flow/code_edit.h"
#include "flow/code_edit_step.h"
#include "ui/editor_page.h"
#include "ui/own_view.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>

namespace vermilion::ui {

void EditorPage::insert(const std::string& text) {
    if (!editable()) {
        return;
    }
    const int start = text_->selection().start(); // the cursor without one
    const int before = text_->characters() - (text_->selection().end() - start);
    {
        const OneStep step(*text_);
        text_->replace(start, text_->selection().end(), text);
    }
    const int end = start + text_->characters() - before;
    text_->select({end, end});
    own_view_show_cursor(view_.get());
}

// The view's own command leaves the moved lines selected, where the next key typed would replace
// them, so the cursor and the selection are put back, within the step: a Redo selects what it did.
void EditorPage::move_lines(bool down) {
    if (!editable()) {
        return;
    }
    // Each place by its line and the character in it, so that it can move with its line.
    const TextSelection selected = text_->selection();
    const std::unique_ptr<EditedText::Hush> hush = text_->hush();
    const int cursor_line = text_->line_of(selected.cursor);
    const int anchor_line = text_->line_of(selected.anchor);
    const int cursor_in_line = selected.cursor - text_->line_start(cursor_line);
    const int anchor_in_line = selected.anchor - text_->line_start(anchor_line);
    const OneStep step(*text_);
    const int moved = !vermilion::move_lines(*text_, down) ? 0 : (down ? 1 : -1);
    // The end of the line, or of the text, for a place beyond it.
    const auto place = [this](int line, int in_line) {
        const int last = text_->line_of(text_->characters());
        if (line > last) {
            return text_->characters();
        }
        const int end = line == last ? text_->characters() : text_->line_start(line + 1) - 1;
        return std::min(text_->line_start(line) + in_line, end);
    };
    text_->select(
        {place(anchor_line + moved, anchor_in_line), place(cursor_line + moved, cursor_in_line)});
    own_view_show_cursor(view_.get());
}

} // namespace vermilion::ui
