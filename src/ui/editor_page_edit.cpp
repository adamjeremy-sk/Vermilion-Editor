// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The commands of the Edit menu that EditorPage carries out itself.

#include "flow/code_edit_step.h"
#include "ui/code_view.h"
#include "ui/editor_page.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>

namespace vermilion::ui {

void EditorPage::insert(const std::string& text) {
    if (!editable()) {
        return;
    }
    const int start = edited_->selection().start(); // the cursor without one
    const int before = edited_->characters();
    {
        const OneStep step(*edited_);
        edited_->replace(start, start, text);
    }
    const int end = start + edited_->characters() - before;
    edited_->select({end, end});
    show_cursor(view_);
}

// The view's own command leaves the moved lines selected, where the next key typed would replace
// them, so the cursor and the selection are put back.
void EditorPage::move_lines(bool down) {
    if (!editable()) {
        return;
    }
    // Each place by its line and the character in it, so that it can move with its line.
    const TextSelection selected = edited_->selection();
    const std::unique_ptr<EditedText::Hush> hush = edited_->hush();
    const int cursor_line = edited_->line_of(selected.cursor);
    const int anchor_line = edited_->line_of(selected.anchor);
    const int cursor_in_line = selected.cursor - edited_->line_start(cursor_line);
    const int anchor_in_line = selected.anchor - edited_->line_start(anchor_line);
    const std::uint64_t before = edits_;
    CodeView::of(GTK_WIDGET(view_)).move_lines(down);
    const int moved = edits_ == before ? 0 : (down ? 1 : -1);
    // The end of the line, or of the text, for a place beyond it.
    const auto place = [this](int line, int in_line) {
        const int last = edited_->line_of(edited_->characters());
        if (line > last) {
            return edited_->characters();
        }
        const int end = line == last ? edited_->characters() : edited_->line_start(line + 1) - 1;
        return std::min(edited_->line_start(line) + in_line, end);
    };
    edited_->select(
        {place(anchor_line + moved, anchor_in_line), place(cursor_line + moved, cursor_in_line)});
    show_cursor(view_);
}

} // namespace vermilion::ui
