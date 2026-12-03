// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The main window's size at a start: the size of Settings, made to fit the screens, or maximized.

#pragma once

#include <gtk/gtk.h>

#include <vector>

#include "core/editor_settings.h"
#include "core/window_size.h"

namespace vermilion::ui {

// The size of every screen of `display` (gdk_display_get_monitors), in the order GDK lists them:
// the width and height of each monitor's geometry, in the same pixels as a window's default size.
// Empty when `display` is null.
std::vector<WindowSize> screen_sizes(GdkDisplay* display);

// Gives `window` (borrowed) its start size: its default size becomes fit_window_size of the
// settings' window_width and window_height and `screens`. When settings.start_maximized is true it
// is also asked to maximize (gtk_window_maximize), so it opens maximized and returns to that
// default size when it is un-maximized. Call it before the window is first shown.
void apply_start_size(GtkWindow* window, const EditorSettings& settings,
                      const std::vector<WindowSize>& screens);

} // namespace vermilion::ui
