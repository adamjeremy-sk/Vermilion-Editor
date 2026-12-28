// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The passage that was selected in a text, which follows the edits made in it (LB-41).

#pragma once

#include <cstddef>
#include <memory>
#include <string>

#include "core/quick_compare.h"
#include "text/edited_text.h"
#include "text/followed_range.h"

namespace vermilion {

// What was selected when it was made, so that Compare with Clipboard can compare the same passage
// again after the selection is gone and the text was edited. Text typed at either end belongs to
// it. It keeps the text. Main loop only.
class TextPassage {
public:
    // Of the selection; without one, the passage is the whole text.
    explicit TextPassage(std::shared_ptr<EditedText> text);

    // True when it is a selection, false when it is the whole text.
    bool selection() const { return range_ != nullptr; }
    // The same, and whether the selection ended with the end of a line, when it was made.
    ComparedPart part() const { return part_; }
    // Where it begins, in characters of the whole text.
    std::size_t start() const;
    // The passage as it is now, in UTF-8.
    std::string text() const;

private:
    std::shared_ptr<EditedText> text_;
    ComparedPart part_ = ComparedPart::Whole;
    std::unique_ptr<FollowedRange> range_;
};

} // namespace vermilion
