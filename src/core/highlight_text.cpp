// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// HighlightText: reads from the first line that is not sure to the first that is the same again.

#include "core/highlight_text.h"

#include <algorithm>
#include <utility>

namespace vermilion {

HighlightText::HighlightText(std::shared_ptr<LineHighlighter> highlighter, int lines, LineText text)
    : highlighter_(std::move(highlighter)), text_(std::move(text)),
      states_(static_cast<std::size_t>(std::max(lines, 1)), kChanged),
      shown_(states_.size(), kBare) {
    states_.front() = kFirstLine;
}

void HighlightText::changed(int first, int removed, int added) {
    long_line_ = -1;
    first = std::clamp(first, 0, lines());
    removed = std::clamp(removed, 0, lines() - first);
    added = std::max(added, removed == lines() ? 1 : 0); // a text has a line at least
    const int after = first + removed;                   // the first line that did not change
    // The states from there on still follow from each other, if they did before.
    if (known_ > after) {
        kept_from_ = after;
        kept_to_ = known_;
    } else if (kept_to_ > after) {
        kept_from_ = std::max(kept_from_, after);
    } else {
        kept_to_ = std::min(kept_to_, first);
    }
    if (kept_to_ > first) {
        kept_from_ += added - removed;
        kept_to_ += added - removed;
    }
    // The first changed line starts as it did: its state comes from the lines before it. With no
    // line in the place of the removed ones, the one that comes up has the state of its old place.
    known_ = std::max(1, std::min(known_, added > 0 && removed > 0 ? first + 1 : first));
    const auto splice = [&](std::vector<LineState>* list) {
        const auto at = list->begin() + first;
        const int same = std::min(removed, added);
        std::fill(at + std::min(same, 1), at + same, kChanged);
        if (added > removed) {
            list->insert(at + same, static_cast<std::size_t>(added - removed), kChanged);
        } else {
            list->erase(at + same, at + removed);
        }
    };
    splice(&states_);
    splice(&shown_);
    if (added > 0) {
        shown_[static_cast<std::size_t>(first)] = kChanged;
    }
    if (states_.front() != kFirstLine) {
        states_.front() = kFirstLine;
        kept_from_ = std::max(kept_from_, 1);
    }
}

LineState HighlightText::read_line(int line, LineLooks* out) {
    const LineState state = states_[static_cast<std::size_t>(line)];
    const std::string text = text_(line);
    if (out == nullptr && text.size() > kLongLine) {
        long_line_ = line;
        long_state_ = state;
        out = &long_looks_;
    }
    return highlighter_->read(text, state, line == 0, out);
}

void HighlightText::read_past(int line, const std::function<bool()>& go_on) {
    while (known_ < lines() && known_ <= line) {
        const LineState next = read_line(known_ - 1, nullptr);
        LineState& place = states_[static_cast<std::size_t>(known_)];
        if (known_ >= kept_from_ && known_ < kept_to_ && place == next) {
            known_ = kept_to_;
        } else {
            if (place != next && place != kChanged) {
                reread_from_ = reread_to_ == 0 ? known_ : std::min(reread_from_, known_);
                reread_to_ = std::max(reread_to_, known_ + 1);
            }
            place = next;
            ++known_;
        }
        if (!go_on()) {
            return;
        }
    }
}

void HighlightText::looks(int line, LineLooks* out) {
    if (line == long_line_ && long_state_ == states_[static_cast<std::size_t>(line)]) {
        *out = long_looks_;
    } else {
        read_line(line, out);
    }
}

bool HighlightText::stale(int line) const {
    return shown_[static_cast<std::size_t>(line)] != states_[static_cast<std::size_t>(line)];
}

void HighlightText::set_shown(int line) {
    shown_[static_cast<std::size_t>(line)] = states_[static_cast<std::size_t>(line)];
}

void HighlightText::nothing_shown() {
    std::fill(shown_.begin(), shown_.end(), kBare);
}

bool HighlightText::take_reread(int* first, int* last) {
    *first = reread_from_;
    *last = std::min(std::exchange(reread_to_, 0), lines());
    return *last > *first;
}

} // namespace vermilion
