// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Builds the diff window: its actions and keys, the bar above the diff view, its opening size.

#include "ui/diff_window.h"

#include <initializer_list>
#include <utility>

namespace vermilion::ui {
namespace {

DiffWindow* self(gpointer data) {
    return static_cast<DiffWindow*>(data);
}

void on_refresh(GSimpleAction*, GVariant*, gpointer data) {
    self(data)->refresh();
}

void on_close(GSimpleAction*, GVariant*, gpointer data) {
    self(data)->close();
}

// The keys of the window's actions, as GTK spells them (the "win." prefix included).
struct DiffKey {
    const char* action;
    const char* accels[2];
};

const DiffKey kKeys[] = {
    {"win.refresh", {"F5", nullptr}},
    {"win.close", {"Escape", nullptr}},
};

// The natural size of `widget` along `orientation`, in pixels.
int natural(GtkWidget* widget, GtkOrientation orientation) {
    int size = 0;
    gtk_widget_measure(widget, orientation, -1, nullptr, &size, nullptr, nullptr);
    return size;
}

} // namespace

DiffWindow::DiffWindow(GtkApplication* app, GtkWindow* parent, Host host)
    : window_(GTK_WINDOW(gtk_application_window_new(app))), host_(std::move(host)) {
    gtk_application_window_set_show_menubar(GTK_APPLICATION_WINDOW(window_), FALSE);
    gtk_window_set_title(window_, "Vermilion Editor Compare");
    if (parent != nullptr) {
        gtk_window_set_transient_for(window_, parent);
        gtk_window_set_destroy_with_parent(window_, TRUE);
    }
    gtk_widget_add_css_class(GTK_WIDGET(window_), "vm-main");
    gtk_widget_add_css_class(GTK_WIDGET(window_), "vm-diff");
    add_actions(app);
    assemble();
    set_opening_size();
}

void DiffWindow::present() {
    gtk_window_present(window_);
}

void DiffWindow::refresh() {
    if (host_.refresh) {
        host_.refresh();
    }
}

void DiffWindow::close() {
    gtk_window_destroy(window_);
}

void DiffWindow::add_actions(GtkApplication* app) {
    const GActionEntry entries[] = {
        {"refresh", on_refresh, nullptr, nullptr, nullptr, {0, 0, 0}},
        {"close", on_close, nullptr, nullptr, nullptr, {0, 0, 0}},
    };
    g_action_map_add_action_entries(G_ACTION_MAP(window_), entries, G_N_ELEMENTS(entries), this);
    for (const DiffKey& key : kKeys) {
        gtk_application_set_accels_for_action(app, key.action, key.accels);
    }
}

void DiffWindow::assemble() {
    GtkWidget* button = gtk_button_new_with_label("Refresh");
    gtk_actionable_set_action_name(GTK_ACTIONABLE(button), "win.refresh");
    gtk_widget_set_tooltip_text(button, "Compare again (F5)");
    GtkWidget* bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(bar, "vm-diff-bar");
    gtk_box_append(GTK_BOX(bar), button);
    GtkWidget* root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_append(GTK_BOX(root), bar);
    gtk_box_append(GTK_BOX(root), view_.widget());
    gtk_window_set_child(window_, root);
}

void DiffWindow::set_opening_size() {
    const int width = view_.text_width(kDiffOpenColumns);
    const int height = view_.text_height(kDiffOpenLines);
    // Each pane asks for exactly the opening size while the window's child is measured, so its
    // natural size holds the bar, both titles, both panes side by side and the status line; then
    // the panes ask for nothing again, so the window can be made smaller than it opens.
    for (DiffPane* pane : {&view_.left(), &view_.right()}) {
        gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(pane->widget()), width);
        gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(pane->widget()), height);
    }
    const int natural_width = natural(gtk_window_get_child(window_), GTK_ORIENTATION_HORIZONTAL);
    const int natural_height = natural(gtk_window_get_child(window_), GTK_ORIENTATION_VERTICAL);
    for (DiffPane* pane : {&view_.left(), &view_.right()}) {
        gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(pane->widget()), -1);
        gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(pane->widget()), -1);
    }
    gtk_window_set_default_size(window_, natural_width, natural_height);
}

} // namespace vermilion::ui
