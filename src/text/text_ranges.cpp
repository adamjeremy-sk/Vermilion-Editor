// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Keeps ranges in two rows, parted where the text was changed last.

#include "text/text_ranges.h"

#include <algorithm>
#include <iterator>

namespace vermilion {

// Afterwards the ranges in before_ are those that end at `place` or before it.
void TextRanges::part_at(int place) {
    while (!before_.empty() && before_.back().to > place) {
        behind_.push_back(turned(before_.back()));
        before_.pop_back();
    }
    while (!behind_.empty() && turned(behind_.back()).to <= place) {
        before_.push_back(turned(behind_.back()));
        behind_.pop_back();
    }
}

// Takes out what lies between the two, so that before_ ends there and behind_ begins there. Whether
// it was the inside of one range, which is two now.
bool TextRanges::take(int from, int to) {
    part_at(from);
    while (!behind_.empty()) {
        const PlaceRange range = turned(behind_.back());
        if (range.from >= to) {
            break;
        }
        behind_.pop_back();
        if (range.from < from) {
            before_.push_back({range.from, from});
        }
        if (range.to > to) {
            behind_.push_back(turned({to, range.to}));
            return range.from < from;
        }
    }
    return false;
}

void TextRanges::changing(int at, int removed, int added) {
    const bool inside = take(at, at + removed);
    characters_ += added - removed;
    if (inside) {
        behind_.back().from = characters_ - before_.back().from;
        before_.pop_back();
    }
}

void TextRanges::remove(int from, int to) {
    if (from < to) {
        take(from, to);
    }
}

void TextRanges::put(int from, int to, const std::vector<PlaceRange>& ranges) {
    if (from < to) {
        take(from, to);
        before_.insert(before_.end(), ranges.begin(), ranges.end());
    }
}

void TextRanges::cover(int from, int to) {
    if (from >= to) {
        return;
    }
    take(from, to);
    if (!before_.empty() && before_.back().to == from) {
        from = before_.back().from;
        before_.pop_back();
    }
    if (!behind_.empty() && turned(behind_.back()).from == to) {
        to = turned(behind_.back()).to;
        behind_.pop_back();
    }
    before_.push_back({from, to});
}

void TextRanges::clear() {
    before_.clear();
    behind_.clear();
}

std::optional<PlaceRange> TextRanges::ending_after(int place) const {
    if (!before_.empty() && before_.back().to > place) {
        return *std::partition_point(
            before_.begin(), before_.end(),
            [place](const PlaceRange& range) { return range.to <= place; });
    }
    const auto found =
        std::partition_point(behind_.rbegin(), behind_.rend(),
                             [this, place](PlaceRange range) { return turned(range).to <= place; });
    return found != behind_.rend() ? std::optional(turned(*found)) : std::nullopt;
}

std::optional<PlaceRange> TextRanges::starting_before(int place) const {
    if (!behind_.empty() && turned(behind_.back()).from < place) {
        return turned(
            *std::partition_point(behind_.begin(), behind_.end(), [this, place](PlaceRange range) {
                return turned(range).from >= place;
            }));
    }
    const auto end =
        std::partition_point(before_.begin(), before_.end(),
                             [place](const PlaceRange& range) { return range.from < place; });
    return end != before_.begin() ? std::optional(*std::prev(end)) : std::nullopt;
}

} // namespace vermilion
