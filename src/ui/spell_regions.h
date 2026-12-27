// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What of a buffer's text is spell checked, by its language, and by which rules.

#pragma once

#include <gtk/gtk.h>

#include <vector>

#include "core/spell_piece.h"
#include "core/spell_words.h"

namespace vermilion::ui {

// The word rules for the buffer's language: Code for the languages of the sections "Source" and
// "Script", Text for every other section and for a buffer without a language.
SpellRules spell_rules_of(GtkTextBuffer* buffer);

// The parts of [start, end) that are not marked as never spell checked, as character ranges counted
// from `start`, in order: that is the code of a programming language (all but its comments and
// strings), and URLs and notes inside a comment, Markdown's code. The lines must have been read
// (TextColours::read_to()); without a language all of [start, end) is one range. Main thread only.
std::vector<CharRange> checked_regions(GtkTextBuffer* buffer, const GtkTextIter& start,
                                       const GtkTextIter& end);

} // namespace vermilion::ui
