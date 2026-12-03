// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The main window's size at a start: the size of Settings, made to fit the screens, or maximized.

#include "ui/start_size.h"

#include "ui/gtkx/object_ptr.h"

namespace vermilion::ui {

std::vector<WindowSize> screen_sizes(GdkDisplay* display) {
    std::vector<WindowSize> sizes;
    if (display == nullptr) {
        return sizes;
    }
    GListModel* monitors = gdk_display_get_monitors(display); // borrowed
    const guint count = g_list_model_get_n_items(monitors);
    for (guint i = 0; i < count; ++i) {
        auto monitor =
            gtkx::ObjectPtr<GdkMonitor>::adopt(GDK_MONITOR(g_list_model_get_item(monitors, i)));
        GdkRectangle geometry{};
        gdk_monitor_get_geometry(monitor.get(), &geometry);
        sizes.push_back(WindowSize{geometry.width, geometry.height});
    }
    return sizes;
}

void apply_start_size(GtkWindow* window, const EditorSettings& settings,
                      const std::vector<WindowSize>& screens) {
    const WindowSize fitted =
        fit_window_size(WindowSize{settings.window_width, settings.window_height}, screens);
    gtk_window_set_default_size(window, fitted.width, fitted.height);
    if (settings.start_maximized) {
        gtk_window_maximize(window);
    }
}

} // namespace vermilion::ui
