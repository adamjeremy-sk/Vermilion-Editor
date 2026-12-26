// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The highlights of a search: which places of a text have one, and their drawing in its view.

#pragma once

#include <gtk/gtk.h>

#include <vector>

#include "core/text_matches.h"

namespace vermilion::ui {

// Shows `matches` (borrowed; they must stay until another call for the buffer; null for none) in
// the view of `buffer`, and draws it again. Call it after every change of them, too.
void show_search_marks(GtkTextBuffer* buffer, const std::vector<TextMatch>* matches);

// Makes `view` the one that show_search_marks() draws again for its buffer. For the makers of the
// views, and whenever a view gets another buffer.
void remember_view_of(GtkTextBuffer* buffer, GtkTextView* view);

// Draws the highlights of the view's buffer that are in view, in the colour of its style scheme.
// For snapshot_layer, below the text. Only what is in view costs anything, whatever the number of
// the matches; the text itself knows nothing of them, so none of it is laid out again.
void draw_search_marks(GtkTextView* view, GtkSnapshot* snapshot);

} // namespace vermilion::ui
