// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The page's part of a merge with its changed file: the text both started from, the edits, and
// their places.

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "flow/code_edit_step.h"
#include "ui/editor_page.h"
#include "ui/own_view.h"

namespace vermilion::ui {

std::optional<MergeTexts> EditorPage::begin_merge() {
    if (busy() || merge_base() == nullptr) {
        return std::nullopt;
    }
    set_locked(true);
    merging_ = true;
    edits_at_merge_ = edits_;
    return MergeTexts{file_->merge_base(), std::make_shared<const std::string>(text()),
                      open_places()};
}

void EditorPage::give_up_merge() {
    merging_ = false;
    set_locked(false);
}

// From the last edit to the first, so that the places of those before it stay as they are.
void EditorPage::make_edits(const GatheredEdits& gathered) {
    const TextSelection selected = text_->selection();
    const std::unique_ptr<EditedText::Hush> hush = text_->hush();
    {
        const OneStep step(*text_);
        for (auto edit = gathered.edits.rbegin(); edit != gathered.edits.rend(); ++edit) {
            text_->replace(static_cast<int>(edit->begin), static_cast<int>(edit->end), edit->text);
        }
    }
    if (gathered.moves.empty()) {
        return; // the cursor went with each edit
    }
    const auto moved = [&gathered](int at) {
        return static_cast<int>(moved_offset(gathered.moves, static_cast<std::size_t>(at)));
    };
    text_->select({moved(selected.anchor), moved(selected.cursor)});
    own_view_show_cursor(view_.get());
}

// The page is unlocked last: until then its edits are held back, and told once.
bool EditorPage::end_merge(const GatheredEdits& edits, const FileStamp& stamp, FileText theirs,
                           const std::vector<DiffPlace>& places) {
    merging_ = false;
    if (edits_ != edits_at_merge_ || !file_->baseline()) {
        set_locked(false);
        return false;
    }
    if (!edits.edits.empty()) {
        make_edits(edits);
    }
    file_->merged(stamp, std::move(theirs));
    if (places.empty()) {
        places_->clear();
    } else {
        places_->set(file_->merge_base().text, text(), places);
    }
    note_places();
    set_locked(false);
    return true;
}

} // namespace vermilion::ui
