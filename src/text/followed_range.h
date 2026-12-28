// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A range of a text that stays around the same characters while the text changes.

#pragma once

#include <cstdint>
#include <memory>

#include "text/edited_text.h"

namespace vermilion {

// What is put in at either end of the range belongs to it. It is gone when the text was emptied,
// and when another one came in its place (EditedText::exchanged()): the next text says nothing of
// the old one. It must not outlive the text.
class FollowedRange {
public:
    FollowedRange(EditedText& text, int from, int to);
    FollowedRange(const FollowedRange&) = delete;
    FollowedRange& operator=(const FollowedRange&) = delete;

    int from() const { return from_; }
    int to() const { return to_; }
    bool gone() const { return gone_ || text_.exchanged() != exchanged_; }

    // While it is set an emptied text is no other text: whoever works on it fills it again.
    void set_kept(bool kept) { kept_ = kept; }

private:
    void changing(int at, int removed, int added);

    const EditedText& text_;
    std::uint64_t exchanged_; // the text's, at the start
    int characters_;          // of the text
    int from_;
    int to_;
    bool gone_ = false;
    bool kept_ = false;
    std::unique_ptr<EditedText::Listener> listener_;
};

} // namespace vermilion
