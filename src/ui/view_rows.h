// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The rows of text in view, and where their characters stand: for what a view draws by itself.

#pragma once

#include <gtk/gtk.h>

#include <functional>

namespace vermilion::ui {

// Where the character at `at` stands, in buffer coordinates; never a width below 0, which GTK gives
// where the text runs from right to left.
GdkRectangle place_of_character(GtkTextView* view, const GtkTextIter& at);

// Calls `row` for each row in view, from the top, with its characters [from, to); of a very long
// row those between the edges of the view.
void for_rows_in_view(GtkTextView* view,
                      const std::function<void(const GtkTextIter& from, const GtkTextIter& to,
                                               const GdkRectangle& visible)>& row);

} // namespace vermilion::ui
