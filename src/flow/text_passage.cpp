// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// TextPassage: a range of the text that goes with the edits.

#include "flow/text_passage.h"

#include <utility>

namespace vermilion {

TextPassage::TextPassage(std::shared_ptr<EditedText> text) : text_(std::move(text)) {
    const TextSelection selected = text_->selection();
    if (!selected.empty()) {
        part_ =
            text_->starts_line(selected.end()) ? ComparedPart::FullLines : ComparedPart::PartOfLine;
        range_ = std::make_unique<FollowedRange>(*text_, selected.start(), selected.end());
    }
}

std::size_t TextPassage::start() const {
    return range_ != nullptr ? static_cast<std::size_t>(range_->from()) : 0;
}

std::string TextPassage::text() const {
    return range_ != nullptr ? text_->piece(range_->from(), range_->to()) : text_->all();
}

} // namespace vermilion
