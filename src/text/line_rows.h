// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// How many rows of the screen each line of a text takes, and which line is at a row.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vermilion {

// A line has one row until something else is said: more where it wraps, none where it is folded
// away. The lines are kept in blocks that know their sum, and a block whose lines all have the same
// number keeps nothing but that; so millions of lines cost next to nothing, and every question
// goes over some thousand sums at most.
class LineRows {
public:
    explicit LineRows(int lines = 1) { reset(lines); }

    // That many lines, each with one row.
    void reset(int lines);

    int lines() const { return lines_; }
    std::int64_t rows() const { return rows_; }

    int rows_of(int line) const;
    void set(int line, int rows);
    void set(int first, int last, int rows); // the lines from `first` up to `last`

    // `removed` lines from `first` on went, and `added` ones came in their place, with a row each.
    void replace(int first, int removed, int added);

    // How many rows are above the line; all of them for lines().
    std::int64_t rows_above(int line) const;

    struct Place {
        int line = 0;
        int row = 0; // of that line, from 0
    };
    // What is at a row, counted from the top. The nearer end for one that is outside; the last line
    // when there is no row at all.
    Place at(std::int64_t row) const;

private:
    struct Block {
        int lines = 0;
        std::int64_t rows = 0;
        std::vector<std::int32_t> of; // for each line; empty: all have the same

        int rows_of(int line) const {
            return of.empty() ? static_cast<int>(rows / lines) : of[static_cast<std::size_t>(line)];
        }
    };
    static Block same(int lines, int rows);

    // Where a block begins.
    struct Start {
        std::size_t block = 0;
        int line = 0;
        std::int64_t rows = 0; // above it
    };
    // The block with the line, or the one behind the last. It is looked for from the one that was
    // found last, for lines that are asked about in their order.
    Start find(int line) const;
    void next(Start& at) const;
    // The blocks from this one on are others now.
    void changed_from(std::size_t block) const;

    std::size_t part_at(int line);
    void join(std::size_t first, std::size_t last);

    std::vector<Block> blocks_; // none is empty
    int lines_ = 0;
    std::int64_t rows_ = 0;
    mutable Start last_; // found last: what is before it holds
};

} // namespace vermilion
