// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The diff of two texts: numbered lines, common ends, anchors, then Myers on each gap.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

#include "core/diff_myers.h"

namespace vermilion {

// The most differing lines one gap between anchors may hold before it is shown as one replaced
// block.
inline constexpr std::size_t kDiffGapCap = 10000;

// The numbering asks the cancel question once for every this many lines.
inline constexpr std::size_t kDiffCancelLines = 4096;

// The limits of one comparison. Tests use small values; the program uses the defaults.
struct DiffLimits {
    std::size_t gap_cap = kDiffGapCap;
    std::uint64_t step_limit = kMyersStepLimit; // Myers steps, shared by all gaps
};

enum class BlockKind {
    Same,    // lines both sides keep: the same number of lines on each side
    Changed, // lines of `a` replaced by lines of `b`; either side may be empty
};

// Line positions count from 0 and `end` is not included. A line is the text up to and including
// its newline; the last line may have none.
struct DiffBlock {
    BlockKind kind = BlockKind::Same;
    std::size_t a_begin = 0;
    std::size_t a_end = 0;
    std::size_t b_begin = 0;
    std::size_t b_end = 0;
    // Only for Changed: the block is shown whole because a limit stopped the search there (more
    // than the gap cap of lines differ, or the step limit is used up), not because nothing is kept.
    bool limited = false;
};

enum class DiffStatus {
    Done,
    Cancelled,
};

struct DiffResult {
    DiffStatus status = DiffStatus::Done;
    // The two texts are byte for byte the same.
    bool identical = false;
    std::size_t a_lines = 0;
    std::size_t b_lines = 0;
    // Only for Done: blocks in order that cover every line of both texts once. No block is empty;
    // two Same blocks never touch, two Changed blocks never touch. Empty for two empty texts.
    std::vector<DiffBlock> blocks;
    // Myers steps taken (all gaps together).
    std::uint64_t steps = 0;
};

// Compares text `a` with text `b`. Equal texts are found first, with no question asked. Otherwise
// `cancelled` (may be empty) is asked once before the numbering, then once every kDiffCancelLines
// lines of it, and by the Myers steps (see diff_myers.h); when it returns true the status is
// Cancelled and `blocks` is empty. The views must stay valid during the call.
DiffResult diff_texts(std::string_view a, std::string_view b, const DiffLimits& limits,
                      const std::function<bool()>& cancelled);

} // namespace vermilion
