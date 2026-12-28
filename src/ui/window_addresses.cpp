// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// WindowAddresses: follows GTK's list of windows.

#include "ui/window_addresses.h"

namespace vermilion::ui {

namespace {

constexpr const char* kKnown = "vermilion-has-address";

// GTK tells the bus when a widget can take the keyboard, or no longer can, and makes sure before
// that it has an address there. It has no function for that alone.
void give_address(GtkWidget* window) {
    const gboolean focusable = gtk_widget_get_focusable(window);
    gtk_widget_set_focusable(window, focusable == FALSE ? TRUE : FALSE);
    gtk_widget_set_focusable(window, focusable);
}

} // namespace

WindowAddresses* WindowAddresses::there_ = nullptr;

WindowAddresses::WindowAddresses()
    : windows_(gtkx::ObjectPtr<GListModel>::ref(gtk_window_get_toplevels())) {
    listed_ = gtkx::connect<void(GListModel*, guint, guint, guint)>(
        windows_.get(), "items-changed", [this](GListModel*, guint, guint, guint) { look_soon(); });
    there_ = this;
    look_soon();
}

WindowAddresses::~WindowAddresses() {
    there_ = nullptr;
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

// GTK gives an address when it maps the window and takes it back when it unmaps it, just before
// this.
void WindowAddresses::on_unmapped(GtkWidget* window, gpointer) {
    if (there_ != nullptr && gtk_widget_in_destruction(window) == FALSE) {
        g_object_set_data(G_OBJECT(window), kKnown, nullptr);
        there_->look_soon();
    }
}

// A window is known by a mark of its own, which goes with it.
void WindowAddresses::look() {
    for (guint i = 0; i < g_list_model_get_n_items(windows_.get()); ++i) {
        auto item =
            gtkx::ObjectPtr<GObject>::adopt(G_OBJECT(g_list_model_get_item(windows_.get(), i)));
        GtkWidget* window = GTK_WIDGET(item.get()); // the list keeps it
        if (g_object_get_data(item.get(), kKnown) != nullptr) {
            continue;
        }
        g_object_set_data(item.get(), kKnown, item.get());
        g_signal_handlers_disconnect_by_func(window, reinterpret_cast<gpointer>(on_unmapped),
                                             nullptr);
        g_signal_connect_after(window, "unmap", G_CALLBACK(on_unmapped), nullptr);
        if (gtk_widget_get_mapped(window) == FALSE && gtk_widget_in_destruction(window) == FALSE) {
            if (gtk_widget_get_visible(window) == FALSE &&
                gtk_widget_get_realized(window) != FALSE) {
                gtk_widget_unrealize(window); // showing it makes it anew
            }
            give_address(window);
        }
    }
}

} // namespace vermilion::ui
