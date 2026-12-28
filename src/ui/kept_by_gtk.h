// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Ways around what GTK 4.14 keeps until the program ends, or gives up too soon.

#pragma once

#include <gtk/gtk.h>

#include "gtkx/object_ptr.h"

namespace vermilion::ui {

// Takes the page at `index` out of a notebook, with its label. GTK 4.14 forgets to give its
// reference to the label back, which then stays with all that is in it: 21 KB for each closed tab.
void remove_page(GtkNotebook* notebook, int index);

// The same for the label of a page that stays until the notebook itself goes. Once for each page.
void free_label_with(GtkNotebook* notebook, int index);

} // namespace vermilion::ui
