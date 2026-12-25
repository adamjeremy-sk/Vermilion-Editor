// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The menus of resources/menus.ui, read in the running program's own translations.

#pragma once

#include <gtk/gtk.h>

#include "ui/gtkx/object_ptr.h"

namespace vermilion::ui {

// A builder that has read every menu of menus.ui: the menu bar, the status bar's menus and the
// sections other files fill. The labels are in the person's language, from the catalogue the rest
// of the program's texts come from (core/translate.h). A menu that is taken from it by its name is
// borrowed; whoever keeps one takes a reference.
gtkx::ObjectPtr<GtkBuilder> build_menus();

} // namespace vermilion::ui
