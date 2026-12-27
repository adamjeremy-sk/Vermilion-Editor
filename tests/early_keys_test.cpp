// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests that a question which has just come up takes no key but Escape, on a real display.

#include "ui/early_keys.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

namespace {

// What the window's own controller makes of a key: true when it keeps it from the buttons.
bool keeps(GtkWindow* window, guint key) {
    GListModel* all = gtk_widget_observe_controllers(GTK_WIDGET(window));
    gboolean kept = FALSE;
    for (guint i = 0; i < g_list_model_get_n_items(all); ++i) {
        auto* one = GTK_EVENT_CONTROLLER(g_list_model_get_item(all, i));
        if (GTK_IS_EVENT_CONTROLLER_KEY(one) &&
            gtk_event_controller_get_propagation_phase(one) == GTK_PHASE_CAPTURE && kept == FALSE) {
            g_signal_emit_by_name(one, "key-pressed", key, 0U, GdkModifierType(0), &kept);
        }
        g_object_unref(one);
    }
    g_object_unref(all);
    return kept != FALSE;
}

TEST(EarlyKeysTest, WhoeverTypesOnAnswersNothing) {
    if (!gtk_init_check()) {
        GTEST_SKIP() << "no display";
    }
    auto* window = GTK_WINDOW(gtk_window_new());
    vermilion::ui::ignore_early_keys(window);
    constexpr gulong kPauseUs = vermilion::ui::kEarlyKeysMs * 1000UL;
    EXPECT_TRUE(keeps(window, GDK_KEY_Tab));
    g_usleep(kPauseUs * 7 / 10);
    EXPECT_TRUE(keeps(window, GDK_KEY_space));
    g_usleep(kPauseUs * 7 / 10);
    EXPECT_TRUE(keeps(window, GDK_KEY_space)) << "no pause yet since the last one";
    EXPECT_FALSE(keeps(window, GDK_KEY_Escape));
    EXPECT_FALSE(keeps(window, GDK_KEY_Return)) << "after Escape or a pause every key counts";
    gtk_window_destroy(window);
}

TEST(EarlyKeysTest, APauseIsEnough) {
    if (!gtk_init_check()) {
        GTEST_SKIP() << "no display";
    }
    auto* window = GTK_WINDOW(gtk_window_new());
    vermilion::ui::ignore_early_keys(window);
    g_usleep(vermilion::ui::kEarlyKeysMs * 1000UL + 20000);
    EXPECT_FALSE(keeps(window, GDK_KEY_Tab));
    EXPECT_FALSE(keeps(window, GDK_KEY_space));
    gtk_window_destroy(window);
}

} // namespace
