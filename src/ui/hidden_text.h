// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The text of a buffer that is not in view.

#pragma once

#include <gtk/gtk.h>

#include <vector>

#include "core/text_matches.h"

namespace vermilion::ui {

// The parts of the text that a tag hides, in order: the folded lines of a comparison, or the rows
// that stand for them once they are shown again.
std::vector<TextMatch> hidden_ranges(GtkTextBuffer* buffer);

// Whether the character at a place is out of view, for whoever asks about many beside each other:
// it is found out once for all that are the same. Without a tag that hides, which is every text but
// a comparison's, it costs nothing.
class HiddenText {
public:
    explicit HiddenText(GtkTextBuffer* buffer) : buffer_(buffer) {} // borrowed

    bool at(int place);
    // To be called when the text or its tags may be others than before.
    void forget();

private:
    GtkTextBuffer* buffer_;
    std::vector<GtkTextTag*> hiding_; // the table's, that say whether a text is seen
    bool asked_ = false;              // hiding_ is as it is now
    int from_ = 0;                    // what is known: nothing at first
    int to_ = 0;
    bool hidden_ = false;
};

// Whether a tag takes the character at `at` out of view now.
bool is_hidden(const GtkTextIter& at);

} // namespace vermilion::ui
