// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Clicks a button before GTK's own handling of the key.

#include "ui/quick_press.h"

namespace vermilion::ui {

namespace {

gboolean on_access_letter(GtkWidget* button, gboolean cycling, gpointer /*data*/) {
    if (cycling != FALSE || gtk_widget_is_sensitive(button) == FALSE) {
        return FALSE;
    }
    g_signal_emit_by_name(button, "clicked");
    return TRUE;
}

gboolean on_key(GtkEventController* keys, guint keyval, guint /*code*/, GdkModifierType held,
                gpointer /*data*/) {
    const bool plain = (held & (GDK_SHIFT_MASK | GDK_CONTROL_MASK | GDK_ALT_MASK)) == 0;
    const bool space = keyval == GDK_KEY_space || keyval == GDK_KEY_KP_Space;
    if (!plain || (!space && !is_enter(keyval))) {
        return FALSE;
    }
    g_signal_emit_by_name(gtk_event_controller_get_widget(keys), "clicked");
    return TRUE;
}

} // namespace

bool is_enter(guint keyval) {
    return keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter || keyval == GDK_KEY_ISO_Enter;
}

void take_every_press(GtkWidget* button) {
    g_signal_connect(button, "mnemonic-activate", G_CALLBACK(on_access_letter), nullptr);
    GtkEventController* keys = gtk_event_controller_key_new(); // the button takes it over
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key), nullptr);
    gtk_widget_add_controller(button, keys);
}

} // namespace vermilion::ui
