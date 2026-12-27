// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The rows of text in view, and where their characters stand: for what a view draws by itself.

#pragma once

#include <gtk/gtk.h>

#include <functional>

#include "ui/gtkx/object_ptr.h"

namespace vermilion::ui {

// Makes `view` the one that view_of() gives for `buffer`, as long as it lives; draw_view_of() draws
// it again, when there is one. For what belongs to a buffer and is seen in its view.
void remember_view_of(GtkTextBuffer* buffer, GtkTextView* view);
gtkx::ObjectPtr<GtkTextView> view_of(GtkTextBuffer* buffer);
void draw_view_of(GtkTextBuffer* buffer);

// Letters that are written from right to left: beside others in one row, characters that follow
// each other need not stand beside each other.
bool runs_to_the_left(gunichar c);

// Where the character at `at` stands, in buffer coordinates; never a width below 0, which GTK gives
// where the text runs from right to left.
GdkRectangle place_of_character(GtkTextView* view, const GtkTextIter& at);

// Calls `row` for each row in view, from the top, with its characters [from, to); of a very long
// row those between the edges of the view.
void for_rows_in_view(GtkTextView* view,
                      const std::function<void(const GtkTextIter& from, const GtkTextIter& to,
                                               const GdkRectangle& visible)>& row);

} // namespace vermilion::ui
