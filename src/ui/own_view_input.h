// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The mouse and the keys in a view of our own text.

#pragma once

#include <gtk/gtk.h>

#include "text/own_text.h"

namespace vermilion::ui {

// Once, for a new view; the second when the view is disposed of, while the text is there.
void add_own_view_input(GtkWidget* view, OwnText& text);
void drop_own_view_input(GtkWidget* view);

// The commands "clipboard.copy" and "selection.select-all", as GTK's texts have them, and the menu
// with both: for the view's class.
void install_own_view_actions(GtkWidgetClass* view);

// When the view is allocated: its menu, if it is open, stays where it points.
void place_own_view_menu(GtkWidget* view);

// What a key does, for the tests as well; false for one that the view has nothing for.
bool own_view_key(GtkWidget* view, guint key, GdkModifierType held);

} // namespace vermilion::ui
