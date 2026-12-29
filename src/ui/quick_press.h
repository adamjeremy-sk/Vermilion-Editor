// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A button that is pressed again and again by the keyboard, as Find Next is.

#pragma once

#include <gtk/gtk.h>

namespace vermilion::ui {

// Whether a key is one of the Enter keys.
bool is_enter(guint keyval);

// GTK holds a button that a key has pressed for a quarter of a second before it is clicked, and it
// takes no other press in that time. This one is clicked at once, by Enter, the space bar and its
// access letter, however quickly they come.
void take_every_press(GtkWidget* button);

} // namespace vermilion::ui
