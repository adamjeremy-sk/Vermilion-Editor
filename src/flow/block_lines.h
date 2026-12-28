// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Which lines are the block of code around a line.

#pragma once

#include <functional>
#include <optional>

#include "text/edited_text.h"

namespace vermilion {

// The first and the last line of a block, both in it.
struct BlockLines {
    int first = 0;
    int last = 0;

    bool operator==(const BlockLines& other) const {
        return first == other.first && last == other.last;
    }
};

// How far up and down it looks. A block that goes beyond is not found.
inline constexpr int kBlockReach = 5000;

// The innermost block around `line`: the line that begins it, those that are indented under that,
// and the one that closes it, if any. Found from the indentation, whatever the language: no parser
// is asked, and a text that is indented like code is one. On the line that begins a block, and on
// the one that closes it, it is that block. A statement that goes on over several lines, with a
// bracket open, begins none.
//
// An empty line belongs to the line after it. A line that `inside` names (it begins inside a
// string or a comment) ends no block, and neither does one with a # in its first column.
//
// Nothing at the outermost level, and nothing when an end is out of reach.
std::optional<BlockLines> block_around(const EditedText& text, int line, int tab_width,
                                       const std::function<bool(int line)>& inside = nullptr);

} // namespace vermilion
