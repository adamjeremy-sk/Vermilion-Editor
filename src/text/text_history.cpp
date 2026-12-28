// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Keeps the states of a text as a tree in the order in which they came.

#include "text/text_history.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace vermilion {

void TextHistory::begin(TextState state) {
    steps_.clear();
    steps_.emplace_back();
    steps_.back().state = std::move(state);
    steps_.back().number = ++last_number_;
    steps_.back().epoch = ++last_epoch_;
    current_ = 0;
}

void TextHistory::read_again(TextState state, TextSelection before) {
    if (!joins_reading()) {
        add(steps_[current_].state, {}, before, {});
    }
    Step& step = steps_[current_];
    step.changes = {change_between(steps_[step.before].state, state)};
    step.state = std::move(state);
    step.number = ++last_number_;
    step.epoch = ++last_epoch_;
    step.read_again = true;
}

void TextHistory::add(TextState state, std::vector<TextChange> changes, TextSelection before,
                      TextSelection after) {
    Step step;
    step.state = std::move(state);
    step.number = ++last_number_;
    step.before = current_;
    step.epoch = steps_[current_].epoch;
    step.changes = std::move(changes);
    step.selected_before = before;
    step.selected_after = after;
    steps_[current_].next = steps_.size();
    current_ = steps_.size();
    steps_.push_back(std::move(step));
}

void TextHistory::extend(TextState state, TextChange change, TextSelection after) {
    Step& step = steps_[current_];
    step.state = std::move(state);
    step.number = ++last_number_;
    step.changes.push_back(change);
    step.selected_after = after;
}

TextHistory::Way TextHistory::undo() {
    const Step& step = steps_[current_];
    Way way;
    way.changes.reserve(step.changes.size());
    std::transform(step.changes.rbegin(), step.changes.rend(), std::back_inserter(way.changes),
                   [](const TextChange& change) {
                       return TextChange{change.at, change.added, change.removed};
                   });
    way.selection = step.selected_before;
    current_ = step.before;
    way.state = steps_[current_].state;
    return way;
}

TextHistory::Way TextHistory::redo() {
    current_ = steps_[current_].next;
    const Step& step = steps_[current_];
    return {step.changes, step.state, step.selected_after};
}

} // namespace vermilion
