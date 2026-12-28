// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What the word is that a key moves over or deletes, and that a double click selects.

#pragma once

#include <gtk/gtk.h>

namespace vermilion::ui {

// A word is a run of letters, digits and "_" ("one_two" is one), or a run of other signs between
// them. Going forward, `at` moves behind the word that it is in or that comes next; going back, to
// the start of the one before. False when it has not moved, or has come to the end of the text.
bool forward_word_end(GtkTextIter* at);
bool backward_word_start(GtkTextIter* at);
bool forward_word_ends(GtkTextIter* at, int count);
bool backward_word_starts(GtkTextIter* at, int count);

// The word at `at`, or the blanks between two words, for a double click.
void word_around(const GtkTextIter& at, GtkTextIter* start, GtkTextIter* end);

} // namespace vermilion::ui
