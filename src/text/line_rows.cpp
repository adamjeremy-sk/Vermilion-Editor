// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Blocks of lines with the sums of their rows.

#include "text/line_rows.h"

#include <algorithm>
#include <iterator>
#include <numeric>
#include <utility>

namespace vermilion {

namespace {

// The most lines of a block that has a number for each. One without may have any number of them.
constexpr int kMost = 1024;
constexpr int kFew = 64;

} // namespace

LineRows::Block LineRows::same(int lines, int rows) {
    Block block;
    block.lines = lines;
    block.rows = static_cast<std::int64_t>(lines) * rows;
    return block;
}

void LineRows::next(Start& at) const {
    const Block& block = blocks_[at.block++];
    at.line += block.lines;
    at.rows += block.rows;
}

LineRows::Start LineRows::find(int line) const {
    Start at = line >= last_.line ? last_ : Start{};
    while (at.block < blocks_.size() && line >= at.line + blocks_[at.block].lines) {
        next(at);
    }
    last_ = at;
    return at;
}

void LineRows::changed_from(std::size_t block) const {
    if (last_.block > block) {
        last_ = {};
    }
}

void LineRows::reset(int lines) {
    last_ = {};
    blocks_.clear();
    if (lines > 0) {
        blocks_.push_back(same(lines, 1));
    }
    lines_ = lines;
    rows_ = lines;
}

// Afterwards a block begins at `line`; which one, or how many there are for the end.
std::size_t LineRows::part_at(int line) {
    const Start start = find(line);
    const std::size_t index = start.block;
    line -= start.line;
    if (line == 0 || index == blocks_.size()) {
        return index;
    }
    Block& block = blocks_[index];
    Block behind;
    if (block.of.empty()) {
        const int rows = block.rows_of(0);
        behind = same(block.lines - line, rows);
        block = same(line, rows);
    } else {
        behind.of.assign(block.of.begin() + line, block.of.end());
        behind.lines = block.lines - line;
        behind.rows = std::accumulate(behind.of.begin(), behind.of.end(), std::int64_t{0});
        block.of.resize(static_cast<std::size_t>(line));
        block.lines = line;
        block.rows -= behind.rows;
    }
    blocks_.insert(blocks_.begin() + static_cast<std::ptrdiff_t>(index) + 1, std::move(behind));
    return index + 1;
}

// Puts neighbours from the block `first` up to `last`, and those at both ends, together where that
// makes one block of the same lines, or one that is not too long: so they never become many.
void LineRows::join(std::size_t first, std::size_t last) {
    std::size_t index = first > 0 ? first - 1 : 0;
    changed_from(index);
    last = std::min(last + 1, blocks_.size());
    while (index + 1 < last) {
        Block& one = blocks_[index];
        Block& next = blocks_[index + 1];
        const bool alike = one.of.empty() && next.of.empty() && one.rows_of(0) == next.rows_of(0);
        if (!alike) {
            if (one.lines + next.lines > kMost) {
                ++index;
                continue;
            }
            if (one.of.empty()) {
                one.of.assign(static_cast<std::size_t>(one.lines), one.rows_of(0));
            }
            for (int line = 0; line < next.lines; ++line) {
                one.of.push_back(next.rows_of(line));
            }
        }
        one.lines += next.lines;
        one.rows += next.rows;
        blocks_.erase(blocks_.begin() + static_cast<std::ptrdiff_t>(index) + 1);
        --last;
    }
}

int LineRows::rows_of(int line) const {
    const Start at = find(line);
    return at.block < blocks_.size() ? blocks_[at.block].rows_of(line - at.line) : 0;
}

void LineRows::set(int line, int rows) {
    Start at = find(line);
    if (at.block == blocks_.size() || blocks_[at.block].rows_of(line - at.line) == rows) {
        return;
    }
    if (blocks_[at.block].of.empty()) { // the lines around it get a number each: more will come
        const int first = at.line + (line - at.line) / kMost * kMost;
        part_at(std::min(first + kMost, at.line + blocks_[at.block].lines));
        part_at(first);
        at = find(line);
        Block& block = blocks_[at.block];
        block.of.assign(static_cast<std::size_t>(block.lines), block.rows_of(0));
    }
    Block& block = blocks_[at.block];
    const int before = block.rows_of(line - at.line);
    block.of[static_cast<std::size_t>(line - at.line)] = rows;
    block.rows += rows - before;
    rows_ += rows - before;
}

void LineRows::set(int first, int last, int rows) {
    first = std::clamp(first, 0, lines_);
    last = std::clamp(last, first, lines_);
    if (first == last) {
        return;
    }
    if (last - first <= kFew) { // no block is parted for so little, and put together again
        for (int line = first; line < last; ++line) {
            set(line, rows);
        }
        return;
    }
    const std::int64_t before = rows_above(last) - rows_above(first);
    const std::size_t from = part_at(first);
    const std::size_t to = part_at(last);
    blocks_[from] = same(last - first, rows);
    blocks_.erase(blocks_.begin() + static_cast<std::ptrdiff_t>(from) + 1,
                  blocks_.begin() + static_cast<std::ptrdiff_t>(to));
    rows_ += blocks_[from].rows - before;
    join(from, from + 1);
}

void LineRows::replace(int first, int removed, int added) {
    first = std::clamp(first, 0, lines_);
    removed = std::clamp(removed, 0, lines_ - first);
    const std::int64_t gone = rows_above(first + removed) - rows_above(first);
    const std::size_t from = part_at(first);
    const std::size_t to = part_at(first + removed);
    blocks_.erase(blocks_.begin() + static_cast<std::ptrdiff_t>(from),
                  blocks_.begin() + static_cast<std::ptrdiff_t>(to));
    if (added > 0) {
        blocks_.insert(blocks_.begin() + static_cast<std::ptrdiff_t>(from), same(added, 1));
    }
    lines_ += added - removed;
    rows_ += added - gone;
    join(from, from + 1);
}

std::int64_t LineRows::rows_above(int line) const {
    const Start at = find(line);
    line -= at.line;
    if (at.block == blocks_.size() || line <= 0) {
        return at.rows;
    }
    const Block& block = blocks_[at.block];
    return at.rows + (block.of.empty() ? static_cast<std::int64_t>(block.rows_of(0)) * line
                                       : std::accumulate(block.of.begin(), block.of.begin() + line,
                                                         std::int64_t{0}));
}

LineRows::Place LineRows::at(std::int64_t row) const {
    if (rows_ == 0) {
        return {std::max(lines_ - 1, 0), 0};
    }
    row = std::clamp<std::int64_t>(row, 0, rows_ - 1);
    Start start = row >= last_.rows ? last_ : Start{};
    while (row >= start.rows + blocks_[start.block].rows) {
        next(start);
    }
    last_ = start;
    row -= start.rows;
    int line = start.line;
    const Block& block = blocks_[start.block];
    if (block.of.empty()) {
        const int each = block.rows_of(0);
        return {line + static_cast<int>(row / each), static_cast<int>(row % each)};
    }
    for (const std::int32_t rows : block.of) {
        if (row < rows) {
            break;
        }
        row -= rows;
        ++line;
    }
    return {line, static_cast<int>(row)};
}

} // namespace vermilion
