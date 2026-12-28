// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The widget that draws a text of our own, to be put into a scrolled window.

#pragma once

#include <gtk/gtk.h>

#include "text/own_text.h"
#include "text/text_layout.h"

namespace vermilion::ui {

// A new view of `text`, which must outlive it, as a floating reference. It draws the rows in view
// and what is selected, follows the text's edits, and scrolls by whole rows (Adam, 27 December
// 2026): there is always a whole one at its top. That row stays there when lines above it change,
// or turn out to have more rows than was guessed. Main loop only.
GtkWidget* own_view_new(OwnText& text);

bool is_own_view(GtkWidget* widget);

void own_view_set_wrap(GtkWidget* view, bool wrap);
void own_view_set_tab_width(GtkWidget* view, int blanks);

// Where everything stands, in rows; an x is counted from the left edge of the text.
TextLayout& own_view_layout(GtkWidget* view);
double own_view_row_height(GtkWidget* view);

// The row at the top edge.
TextLayout::Row own_view_top(GtkWidget* view);

} // namespace vermilion::ui
