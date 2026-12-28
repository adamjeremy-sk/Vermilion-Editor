// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What a screen reader is told of a view of our own text.

#pragma once

#include <gtk/gtk.h>

#include "text/own_text.h"

namespace vermilion::ui {

// GtkAccessibleText for the view's class. Whatever place is asked for, the nearer end of the text
// is taken for one outside.
void own_view_accessible_text(GtkAccessibleTextInterface* functions);

// Once, for a new view: from then on edits and selections are told. The second when the view is
// disposed of, while the text is there.
void add_own_view_accessible(GtkWidget* view, OwnText& text);
void drop_own_view_accessible(GtkWidget* view);

} // namespace vermilion::ui
