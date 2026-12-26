// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for what a page tells of an Undo and a Redo: once, however many edits they are.

#include <gtest/gtest.h>

#include <gtk/gtk.h>
#include <unistd.h>

#include <fstream>
#include <string>

#include "test_resource.h"
#include "ui/editor_page.h"

namespace {

using vermilion::ui::DocumentLoader;
using vermilion::ui::DocumentSaver;
using vermilion::ui::EditorPage;

struct Told {
    int edits = 0;
    int cursors = 0;
};

EditorPage::Callbacks counting(Told& told) {
    return EditorPage::Callbacks{[] {},
                                 [](int) {},
                                 [](bool) {},
                                 [&told] { ++told.cursors; },
                                 [](int) {},
                                 [](DocumentLoader::Outcome, const std::string&) {},
                                 [] {},
                                 [](DocumentSaver::Outcome, const std::string&) {},
                                 [&told] { ++told.edits; }};
}

TEST(PageHistoryTest, AnUndoAndARedoOfManyEditsAreToldOnce) {
    if (!gtk_init_check()) {
        GTEST_SKIP() << "no display";
    }
    gtk_source_init();
    test_resource::register_once();
    Told told;
    EditorPage page(counting(told));
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(page.buffer()); // borrowed
    gtk_text_buffer_set_enable_undo(buffer, TRUE);
    gtk_text_buffer_set_text(buffer, std::string(400, 'a').c_str(), -1);
    gtk_text_buffer_begin_user_action(buffer); // as a Replace All makes them
    for (int at = 0; at < 400; at += 2) {
        GtkTextIter begin;
        GtkTextIter end;
        gtk_text_buffer_get_iter_at_offset(buffer, &begin, at);
        gtk_text_buffer_get_iter_at_offset(buffer, &end, at + 1);
        gtk_text_buffer_delete(buffer, &begin, &end);
        gtk_text_buffer_insert(buffer, &begin, "b", -1);
    }
    gtk_text_buffer_end_user_action(buffer);
    const std::string replaced = page.text();
    told = Told{};
    gtk_text_buffer_undo(buffer);
    EXPECT_EQ(page.text(), std::string(400, 'a'));
    EXPECT_EQ(told.edits, 1);
    EXPECT_EQ(told.cursors, 1);
    told = Told{};
    gtk_text_buffer_redo(buffer);
    EXPECT_EQ(page.text(), replaced);
    EXPECT_EQ(told.edits, 1);
    EXPECT_LE(told.cursors, 1);
    // Afterwards every edit is told again.
    told = Told{};
    gtk_text_buffer_insert_at_cursor(buffer, "x", -1);
    gtk_text_buffer_insert_at_cursor(buffer, "y", -1);
    EXPECT_EQ(told.edits, 2);
}

long resident_mb() {
    std::ifstream status("/proc/self/statm");
    long all = 0;
    long resident = 0;
    status >> all >> resident;
    return resident * (sysconf(_SC_PAGESIZE) / 1024) / 1024;
}

// LB-77: the view laid out every place that an Undo went through and kept them all.
TEST(PageHistoryTest, AnUndoOfManyEditsNeedsNoMemoryOfItsOwn) {
    if (!gtk_init_check()) {
        GTEST_SKIP() << "no display";
    }
    gtk_source_init();
    test_resource::register_once();
    Told told;
    EditorPage page(counting(told));
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(page.buffer()); // borrowed
    auto* window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_default_size(window, 700, 500);
    gtk_window_set_child(window, page.widget());
    constexpr int kEdits = 30000;
    std::string text;
    for (int i = 0; i < kEdits; ++i) {
        text += "foo, and some more of the line that it stands in\n";
    }
    gtk_text_buffer_set_text(buffer, text.c_str(), -1);
    gtk_window_present(window);
    const auto spin = [](int ms) {
        const gint64 end = g_get_monotonic_time() + static_cast<gint64>(ms) * 1000;
        while (g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
    };
    spin(1500);
    gtk_text_buffer_begin_user_action(buffer);
    for (int i = 0; i < kEdits; ++i) {
        GtkTextIter begin;
        gtk_text_buffer_get_iter_at_line(buffer, &begin, i);
        GtkTextIter end = begin;
        gtk_text_iter_forward_chars(&end, 3);
        gtk_text_buffer_delete(buffer, &begin, &end);
        gtk_text_buffer_insert(buffer, &begin, "barr", -1);
    }
    gtk_text_buffer_end_user_action(buffer);
    spin(500);
    const long before = resident_mb();
    gtk_text_buffer_undo(buffer);
    EXPECT_LT(resident_mb() - before, 40); // 120 and more, had the view gone along
    EXPECT_EQ(page.text(), text);
    // The view follows the cursor again.
    GtkTextIter third;
    gtk_text_buffer_get_iter_at_line(buffer, &third, 2);
    told = Told{};
    gtk_text_buffer_place_cursor(buffer, &third);
    EXPECT_EQ(told.cursors, 1);
    gtk_window_set_child(window, nullptr);
    gtk_window_destroy(window);
}

} // namespace
