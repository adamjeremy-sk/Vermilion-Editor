// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the way around a label that GTK 4.14 keeps (it skips without a display).

#include "ui/kept_by_gtk.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include "diff_pixels.h"
#include "gtkx/object_ptr.h"

namespace {

TEST(KeptByGtkTest, ALabelGoesWithItsTab) {
    if (!gtk_init_check()) {
        GTEST_SKIP() << "no display";
    }
    GtkWidget* window = gtk_window_new();
    GtkWidget* notebook = gtk_notebook_new();
    gtk_window_set_child(GTK_WINDOW(window), notebook);
    const auto add = [notebook](gpointer* gone, bool held) {
        GtkWidget* label = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_box_append(GTK_BOX(label), gtk_label_new("tab"));
        gtk_notebook_append_page(GTK_NOTEBOOK(notebook), gtk_label_new("page"), label);
        *gone = label;
        g_object_add_weak_pointer(G_OBJECT(label), gone);
        return held ? vermilion::gtkx::ObjectPtr<GtkWidget>::ref(label)
                    : vermilion::gtkx::ObjectPtr<GtkWidget>();
    };
    gpointer labels[4] = {};
    add(&labels[0], false);
    const vermilion::gtkx::ObjectPtr<GtkWidget> held = add(&labels[1], true);
    add(&labels[2], false);
    add(&labels[3], false);
    gtk_window_present(GTK_WINDOW(window));
    diff_pixels::spin(200);
    vermilion::ui::remove_page(GTK_NOTEBOOK(notebook), 0);
    vermilion::ui::remove_page(GTK_NOTEBOOK(notebook), 0);
    diff_pixels::spin(200);
    EXPECT_EQ(labels[0], nullptr);
    ASSERT_NE(labels[1], nullptr) << "somebody else holds it";
    EXPECT_EQ(G_OBJECT(labels[1])->ref_count, 1U);
    vermilion::ui::free_label_with(GTK_NOTEBOOK(notebook), 0);
    vermilion::ui::free_label_with(GTK_NOTEBOOK(notebook), 1);
    gtk_window_destroy(GTK_WINDOW(window));
    diff_pixels::spin(200);
    EXPECT_EQ(labels[2], nullptr);
    EXPECT_EQ(labels[3], nullptr);
}

} // namespace
