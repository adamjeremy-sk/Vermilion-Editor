// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// WindowAddresses: follows GTK's list of windows.

#include "ui/window_addresses.h"

namespace vermilion::ui {

namespace {

// GTK tells the bus when a widget can take the keyboard, or no longer can, and makes sure before
// that it has an address there. It has no function for that alone.
void give_address(GtkWidget* window) {
    const gboolean focusable = gtk_widget_get_focusable(window);
    gtk_widget_set_focusable(window, focusable == FALSE ? TRUE : FALSE);
    gtk_widget_set_focusable(window, focusable);
}

} // namespace

WindowAddresses::WindowAddresses()
    : windows_(gtkx::ObjectPtr<GListModel>::ref(gtk_window_get_toplevels())) {
    listed_ = gtkx::connect<void(GListModel*, guint, guint, guint)>(
        windows_.get(), "items-changed", [this](GListModel*, guint, guint, guint) { look_soon(); });
    look_soon();
}

WindowAddresses::~WindowAddresses() {
    if (soon_ != 0) {
        g_source_remove(soon_);
    }
}

// A window is listed in the middle of its making. Requests are answered at the default priority, so
// this comes before the next one.
void WindowAddresses::look_soon() {
    if (soon_ == 0) {
        soon_ = g_idle_add_full(
            G_PRIORITY_HIGH,
            [](gpointer data) -> gboolean {
                auto* self = static_cast<WindowAddresses*>(data);
                self->soon_ = 0;
                self->look();
                return G_SOURCE_REMOVE;
            },
            this, nullptr); // the destructor removes it
    }
}

// A window is known by a mark of its own, which goes with it.
void WindowAddresses::look() {
    constexpr const char* kKnown = "vermilion-has-address";
    for (guint i = 0; i < g_list_model_get_n_items(windows_.get()); ++i) {
        auto item =
            gtkx::ObjectPtr<GObject>::adopt(G_OBJECT(g_list_model_get_item(windows_.get(), i)));
        GtkWidget* window = GTK_WIDGET(item.get()); // the list keeps it
        if (g_object_get_data(item.get(), kKnown) != nullptr) {
            continue;
        }
        g_object_set_data(item.get(), kKnown, item.get());
        // GTK gives an address when it maps the window and takes it back when it unmaps it, just
        // before this. The handler holds nothing, so it may stay for as long as the window.
        const auto unmapped = +[](GtkWidget* gone, gpointer) {
            if (gtk_widget_in_destruction(gone) == FALSE) {
                give_address(gone);
            }
        };
        g_signal_connect_after(window, "unmap", G_CALLBACK(unmapped), nullptr);
        if (gtk_widget_get_mapped(window) == FALSE) {
            give_address(window);
        }
    }
}

} // namespace vermilion::ui
