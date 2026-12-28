// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The diff pane's folds: opened alone or all shown, a click on a marker and the pointer over it.

#include "ui/diff_pane.h"

#include <algorithm>
#include <utility>

namespace vermilion::ui {

// Shows the rows and hides the marker, or the other way round.
void DiffPane::fold(const DiffFold& fold, bool open) {
    TextLayout& layout = own_view_layout(view_);
    const auto marker = static_cast<int>(fold.marker);
    const auto begin = static_cast<int>(fold.begin);
    const auto end = static_cast<int>(fold.end);
    if (open) {
        layout.show(begin, end);
        layout.hide(marker, marker + 1);
    } else {
        layout.show(marker, marker + 1);
        layout.hide(begin, end);
    }
}

bool DiffPane::fold_open(std::size_t index) const {
    return index < folds_.size() &&
           (all_shown_ || std::binary_search(opened_.begin(), opened_.end(), index));
}

void DiffPane::open_fold(std::size_t index) {
    if (index >= folds_.size() || fold_open(index)) {
        return;
    }
    fold(folds_[index], true);
    opened_.insert(std::upper_bound(opened_.begin(), opened_.end(), index), index);
    gtk_widget_queue_allocate(view_);
}

void DiffPane::show_all_folds(bool all) {
    if (folds_.empty()) {
        return;
    }
    for (const DiffFold& one : folds_) {
        fold(one, all);
    }
    opened_.clear();
    all_shown_ = all;
    gtk_widget_queue_allocate(view_);
}

void DiffPane::set_fold_listener(std::function<void(std::size_t)> clicked) {
    fold_listener_ = std::move(clicked);
}

bool DiffPane::click_at(double x, double y) {
    if (!text_->selection().empty()) {
        return false;
    }
    const std::size_t index = closed_marker_at(x, y);
    if (index >= folds_.size()) {
        return false;
    }
    if (fold_listener_) {
        fold_listener_(index);
    }
    return true;
}

void DiffPane::hover_at(double x, double y) {
    set_pointer(closed_marker_at(x, y) < folds_.size());
}

std::size_t DiffPane::closed_marker(int row) const {
    const auto at = static_cast<std::size_t>(row);
    const auto fold =
        std::lower_bound(folds_.begin(), folds_.end(), at,
                         [](const DiffFold& one, std::size_t of) { return one.marker < of; });
    const auto index = static_cast<std::size_t>(fold - folds_.begin());
    return fold != folds_.end() && fold->marker == at && !fold_open(index) ? index : folds_.size();
}

std::size_t DiffPane::closed_marker_at(double x, double y) const {
    const int row = x >= 0 ? own_view_line_at(view_, y) : -1; // beside the numbers too
    return row >= 0 ? closed_marker(row) : folds_.size();
}

void DiffPane::set_pointer(bool hand) {
    pointer_on_marker_ = hand;
    gtk_widget_set_cursor_from_name(view_, hand ? "pointer" : "text");
}

} // namespace vermilion::ui
