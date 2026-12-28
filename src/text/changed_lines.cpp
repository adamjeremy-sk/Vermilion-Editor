// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Makes one range of all edits, and lines of the range when it is asked.

#include "text/changed_lines.h"

#include <algorithm>
#include <utility>

namespace vermilion {

ChangedLines::ChangedLines(OwnText& text) : text_(text), seen_(text.state()) {
    listener_ =
        text_.listen([this](int at, int removed, int added) { changing(at, removed, added); });
}

// Told before the text is changed, so nothing is asked of it here.
void ChangedLines::changing(int at, int removed, int added) {
    if (!std::exchange(any_, true)) {
        from_ = at;
        seen_to_ = at + removed;
        to_ = at + added;
        return;
    }
    // Both ranges are made one; what is behind it has moved by the same way in both texts.
    const int end = std::max(to_, at + removed);
    seen_to_ += end - to_;
    to_ = end - removed + added;
    from_ = std::min(from_, at);
}

bool ChangedLines::take(Change* change) {
    if (!std::exchange(any_, false)) {
        return false;
    }
    change->before = std::exchange(seen_, text_.state());
    change->first = change->before.line_of(from_);
    change->gone = change->before.line_of(seen_to_) + 1 - change->first;
    change->come = seen_.line_of(to_) + 1 - change->first;
    change->from = from_;
    change->before_to = seen_to_;
    change->now_to = to_;
    return true;
}

} // namespace vermilion
