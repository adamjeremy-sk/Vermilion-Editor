// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Which lines of a text its edits have changed, for who looks at it now and then.

#pragma once

#include <memory>

#include "text/own_text.h"

namespace vermilion {

// However many edits there were since the last take(), they are one change: the lines from the
// first that was touched up to the last. It must not outlive the text. Main loop only.
class ChangedLines {
public:
    explicit ChangedLines(OwnText& text);

    // From `first` on `gone` lines of `before` went, and `come` lines of the text as it is now
    // stand in their place. At least one each: a line in which something was typed is another one.
    struct Change {
        TextState before;
        int first = 0;
        int gone = 0;
        int come = 0;
        // The same in characters: those of `before` from `from` up to `before_to` went, and those
        // up to `now_to` came.
        int from = 0;
        int before_to = 0;
        int now_to = 0;
    };
    bool any() const { return any_; }
    // False when there was no edit since.
    bool take(Change* change);

    // The text as it was at the last take(), or at the start.
    const TextState& seen() const { return seen_; }

private:
    void changing(int at, int removed, int added);

    OwnText& text_;
    TextState seen_;
    // The edits since: from the same place on, up to one place in the text that was seen last and
    // one in the text as it is.
    bool any_ = false;
    int from_ = 0;
    int seen_to_ = 0;
    int to_ = 0;
    std::unique_ptr<EditedText::Listener> listener_;
};

} // namespace vermilion
