// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The keys of the code view, for its class (ui/code_view.cpp).

#pragma once

#include <gtk/gtk.h>

namespace vermilion::ui {

// The keys that are the same for every code view.
void add_code_view_bindings(GtkWidgetClass* klass);

} // namespace vermilion::ui
