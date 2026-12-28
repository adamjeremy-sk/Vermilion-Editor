// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Moves the two ends of a range with every change of its text.

#include "text/followed_range.h"

#include <algorithm>

namespace vermilion {

FollowedRange::FollowedRange(EditedText& text, int from, int to)
    : text_(text), exchanged_(text.exchanged()), characters_(text.characters()), from_(from),
      to_(to), listener_(text.listen(
                   [this](int at, int removed, int added) { changing(at, removed, added); })) {}

void FollowedRange::changing(int at, int removed, int added) {
    if (!kept_ && removed > 0 && added == 0 && removed == characters_) {
        gone_ = true;
    }
    characters_ += added - removed;
    const auto less = [at, removed](int place) {
        return place <= at ? place : std::max(at, place - removed);
    };
    from_ = less(from_);
    to_ = less(to_);
    if (at < from_) {
        from_ += added;
    }
    if (at <= to_) {
        to_ += added;
    }
}

} // namespace vermilion
