// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Many ranges of a text that stay around the same characters while the text changes.

#pragma once

#include <cstddef>
#include <optional>
#include <vector>

namespace vermilion {

// The characters from `from` up to `to`.
struct PlaceRange {
    int from = 0;
    int to = 0;

    bool operator==(const PlaceRange& other) const { return from == other.from && to == other.to; }
};

// Ranges in the order of the text, none of them empty and no two with a character in common. What
// is typed inside a range belongs to it, what is typed at either end does not; a range of which
// nothing is left is gone. Each change must be told, once, by changing().
//
// The ranges before the last change count from the start of the text and those behind it from its
// end, so a change moves none of them: it costs as much as there are ranges between it and the
// change before. A quarter of a million changes in a row take no longer than their number.
class TextRanges {
public:
    explicit TextRanges(int characters) : characters_(characters) {}

    // At `at`, `removed` characters go and `added` ones come (EditedText::Changing).
    void changing(int at, int removed, int added);

    // Nothing from `from` up to `to` is in a range any more.
    void remove(int from, int to);
    // The same, and then `ranges` are there: in order, and none of them outside.
    void put(int from, int to, const std::vector<PlaceRange>& ranges);
    // All from `from` up to `to` is in one range, with those that touch it.
    void cover(int from, int to);
    void clear();

    // The first range that ends behind `place`: the one that holds the character there, or the
    // next.
    std::optional<PlaceRange> ending_after(int place) const;
    // The last range that begins before `place`.
    std::optional<PlaceRange> starting_before(int place) const;

    bool empty() const { return before_.empty() && behind_.empty(); }
    std::size_t size() const { return before_.size() + behind_.size(); }

private:
    // Counts from the end of the text what counts from its start, and the other way round.
    PlaceRange turned(PlaceRange range) const {
        return {characters_ - range.from, characters_ - range.to};
    }
    void part_at(int place);
    bool take(int from, int to);

    int characters_;
    std::vector<PlaceRange> before_; // the first ones, in order
    std::vector<PlaceRange> behind_; // the others, turned(), the last one first
};

} // namespace vermilion
