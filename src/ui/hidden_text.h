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

// Whether a tag takes the character at `at` out of view now.
bool is_hidden(const GtkTextIter& at);

} // namespace vermilion::ui
