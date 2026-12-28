// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The question in which of the open tabs Replace All is to work.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <vector>

#include "flow/replace_in_tabs.h"

namespace vermilion::ui {

// A modal window over `parent` with a line for each of `found`: a tick box, ticked at first, with
// the name of the tab (its path, where two have the same name), and its number of matches. Then
// "Replace", for as long as one is ticked, and Cancel, which is also Escape and the title bar's
// button. `on_answer` runs once: with the ticked ones, or with none for Cancel. It does not run
// when the window is destroyed by somebody else. GTK owns the window, which is given back.
GtkWindow* ask_which_tabs(GtkWindow* parent, const std::vector<ReplaceInTabs::Counted>& found,
                          std::function<void(const std::vector<DocumentId>&)> on_answer);

} // namespace vermilion::ui
