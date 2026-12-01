// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The diff pane's folds: one opened alone, every fold shown, and every fold closed again.

#include <algorithm>

#include "ui/diff_pane.h"

namespace vermilion::ui {

bool DiffPane::fold_open(std::size_t index) const {
    if (index >= shown_folds_.size()) {
        return false;
    }
    return all_shown_ || std::find(opened_.begin(), opened_.end(), index) != opened_.end();
}

void DiffPane::open_fold(std::size_t index) {
    if (index >= shown_folds_.size() || fold_open(index)) {
        return;
    }
    vermilion::ui::open_fold(GTK_TEXT_BUFFER(shown_.get()), shown_tags_, shown_folds_[index]);
    opened_.push_back(index);
}

void DiffPane::show_all_folds(bool all) {
    if (shown_folds_.empty()) {
        return;
    }
    vermilion::ui::show_all_folds(shown_tags_, all);
    if (!all) {
        for (std::size_t index : opened_) {
            close_fold(GTK_TEXT_BUFFER(shown_.get()), shown_tags_, shown_folds_[index]);
        }
        opened_.clear();
    }
    all_shown_ = all;
}

} // namespace vermilion::ui
