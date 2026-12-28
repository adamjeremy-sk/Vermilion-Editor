// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Where a pasted text goes that is still on its way.

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "text/edited_text.h"
#include "text/text_ranges.h"

namespace vermilion {

// A text from elsewhere, with the line ends that ours has: LF alone.
std::string with_line_feeds(std::string_view text);

// Settled when the text is asked for: a place, or what is selected around it, which the text
// replaces. What is typed, selected or moved to meanwhile comes after it, as if it had come at
// once: only the characters that were selected then are replaced, never one that came in between
// them since. It must not outlive the document's text. Main loop only.
class LatePaste {
public:
    // `editable` says whether the text can be edited at the moment.
    LatePaste(EditedText& text, int at, std::function<bool()> editable);
    ~LatePaste();
    LatePaste(const LatePaste&) = delete;
    LatePaste& operator=(const LatePaste&) = delete;

    // The pasted text has come. A step of Undo of its own; nothing in a text that is read-only.
    // False when it could be edited when the paste was asked for and cannot be now, as while it is
    // read again.
    bool put_in(std::string_view pasted);
    // Behind it, once it is in; -1 before.
    int end() const { return end_; }

private:
    void changing(int at, int removed, int added);

    EditedText& text_;
    std::function<bool()> editable_;
    bool was_editable_;
    int characters_;
    int at_;            // stays before what is typed at it
    TextRanges chosen_; // what it replaces
    int end_ = -1;
    // The file was read again: no place in the old text says anything of the new one, and the text
    // goes to the cursor, which was put back to where it had been.
    bool replaced_ = false;
    std::unique_ptr<EditedText::Listener> listener_;
};

} // namespace vermilion
