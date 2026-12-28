// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What the word is that a key moves over or deletes, and that a double click selects.

#pragma once

#include "flow/text_words.h"
#include "text/text_ranges.h"

namespace vermilion {

// A word is a run of letters, digits and "_" ("one_two" is one), or a run of other signs between
// them. Going forward, `at` moves behind the word that it is in or that comes next; going back, to
// the start of the one before. False when it has not moved, or has come to the end of the text.
bool forward_word_end(TextWords& words, int* at);
bool backward_word_start(TextWords& words, int* at);
bool forward_word_ends(TextWords& words, int* at, int count);
bool backward_word_starts(TextWords& words, int* at, int count);

// Where the cursor goes from a place by so many words, back when below 0. Where there is no word
// any more: the end of the line, or of the next one from there; or the line's start.
int place_after_words(TextWords& words, int from, int count);

// The word at `at`, or the blanks between two words, for a double click.
PlaceRange word_around(TextWords& words, int at);

} // namespace vermilion
