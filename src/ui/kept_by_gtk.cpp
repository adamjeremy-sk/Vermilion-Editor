// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The labels of a notebook's pages, given back.

#include "ui/kept_by_gtk.h"

#include <string>

namespace vermilion::ui {

namespace {

// Tried once on a notebook that nobody sees: a GTK that has been mended keeps nothing, and one
// reference too many given back would end the program.
bool gtk_keeps_labels() {
    static const bool keeps = [] {
        auto notebook = gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_notebook_new());
        auto label = gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_label_new(""));
        gtk_notebook_append_page(GTK_NOTEBOOK(notebook.get()), gtk_label_new(""), label.get());
        gtk_notebook_remove_page(GTK_NOTEBOOK(notebook.get()), 0);
        const bool kept = G_OBJECT(label.get())->ref_count == 2; // ours, and the forgotten one
        if (kept) {
            g_object_unref(label.get());
        }
        return kept;
    }();
    return keeps;
}

void give_back(gpointer label) {
    if (gtk_keeps_labels()) {
        g_object_unref(label);
    }
    g_object_unref(label); // the one that was taken to find it again
}

} // namespace

void remove_page(GtkNotebook* notebook, int index) {
    GtkWidget* page = gtk_notebook_get_nth_page(notebook, index); // borrowed
    GtkWidget* label =
        page != nullptr ? gtk_notebook_get_tab_label(notebook, page) : nullptr; // borrowed
    if (label != nullptr) {
        g_object_ref(label);
    }
    gtk_notebook_remove_page(notebook, index);
    if (label != nullptr) {
        give_back(label);
    }
}

void free_label_with(GtkNotebook* notebook, int index) {
    GtkWidget* page = gtk_notebook_get_nth_page(notebook, index); // borrowed
    GtkWidget* label =
        page != nullptr ? gtk_notebook_get_tab_label(notebook, page) : nullptr; // borrowed
    if (label != nullptr) {
        const std::string key = "vermilion-label-" + std::to_string(index);
        // Given back when the notebook is no more, and with it every page.
        g_object_set_data_full(G_OBJECT(notebook), key.c_str(), g_object_ref(label), &give_back);
    }
}

} // namespace vermilion::ui
