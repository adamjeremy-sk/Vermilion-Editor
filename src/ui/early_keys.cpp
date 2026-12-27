// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Takes the first keys of a new question before its buttons do.

#include "ui/early_keys.h"

#include <memory>

#include "gtkx/signal.h"

namespace vermilion::ui {

void ignore_early_keys(GtkWindow* window) {
    GtkEventController* keys = gtk_event_controller_key_new(); // floating; the window takes it over
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    const auto quiet_until = std::make_shared<gint64>(g_get_monotonic_time() + kEarlyKeysMs * 1000);
    gtkx::connect<void(GtkWidget*)>(window, "map", [quiet_until](GtkWidget*) {
        *quiet_until = g_get_monotonic_time() + kEarlyKeysMs * 1000;
    }).detach();
    gtkx::connect<gboolean(GtkEventControllerKey*, guint, guint, GdkModifierType)>(
        keys, "key-pressed",
        [quiet_until](GtkEventControllerKey*, guint key, guint, GdkModifierType) -> gboolean {
            const gint64 now = g_get_monotonic_time();
            if (key == GDK_KEY_Escape || now >= *quiet_until) {
                *quiet_until = 0;
                return FALSE;
            }
            *quiet_until = now + kEarlyKeysMs * 1000;
            return TRUE;
        })
        .detach();
    gtk_widget_add_controller(GTK_WIDGET(window), keys);
}

NewWindows::NewWindows() : before_(gtk_window_list_toplevels()) {}

NewWindows::~NewWindows() {
    g_list_free(before_);
}

GtkWindow* NewWindows::over(GtkWindow* parent) const {
    GList* now = gtk_window_list_toplevels();
    GtkWindow* found = nullptr;
    for (const GList* one = now; one != nullptr; one = one->next) {
        auto* window = GTK_WINDOW(one->data);
        if (g_list_find(before_, window) == nullptr &&
            gtk_window_get_transient_for(window) == parent) {
            found = window;
        }
    }
    g_list_free(now);
    return found;
}

} // namespace vermilion::ui
