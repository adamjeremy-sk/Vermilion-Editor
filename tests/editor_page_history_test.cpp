// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for what a page tells of an Undo and a Redo: once, however many edits they are.

#include <gtest/gtest.h>

#include <gtk/gtk.h>
#include <unistd.h>

#include <fstream>
#include <string>

#include "own_text_util.h"
#include "test_resource.h"
#include "ui/editor_page.h"

namespace {

using vermilion::DocumentSaver;
using vermilion::OwnText;
using vermilion::test::set_all;
using vermilion::test::type_in;
using vermilion::ui::EditorPage;
using vermilion::ui::LoadOutcome;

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
                                 [](LoadOutcome) {},
                                 [] {},
                                 [](DocumentSaver::Outcome, const std::string&) {},
                                 [&told] { ++told.edits; }};
}

TEST(PageHistoryTest, AnUndoAndARedoOfManyEditsAreToldOnce) {
    if (!gtk_init_check()) {
        GTEST_SKIP() << "no display";
    }
    test_resource::register_once();
    Told told;
    EditorPage page(counting(told));
    OwnText& document = *page.document();
    set_all(document, std::string(400, 'a'));
    document.begin_step(); // as a Replace All makes them
    for (int at = 0; at < 400; at += 2) {
        document.replace(at, at + 1, "");
        document.replace(at, at, "b");
    }
    document.end_step();
    const std::string replaced = page.text();
    told = Told{};
    document.undo();
    EXPECT_EQ(page.text(), std::string(400, 'a'));
    EXPECT_EQ(told.edits, 1);
    EXPECT_LE(told.cursors, 1); // none when it stands where it stood
    told = Told{};
    document.redo();
    EXPECT_EQ(page.text(), replaced);
    EXPECT_EQ(told.edits, 1);
    EXPECT_LE(told.cursors, 1);
    // Afterwards every edit is told again.
    told = Told{};
    type_in(document, "x");
    type_in(document, "y");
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
    test_resource::register_once();
    Told told;
    EditorPage page(counting(told));
    OwnText& document = *page.document();
    auto* window = GTK_WINDOW(gtk_window_new());
    gtk_window_set_default_size(window, 700, 500);
    gtk_window_set_child(window, page.widget());
    constexpr int kEdits = 30000;
    std::string text;
    for (int i = 0; i < kEdits; ++i) {
        text += "foo, and some more of the line that it stands in\n";
    }
    set_all(document, text);
    gtk_window_present(window);
    const auto spin = [](int ms) {
        const gint64 end = g_get_monotonic_time() + static_cast<gint64>(ms) * 1000;
        while (g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
    };
    spin(1500);
    document.begin_step();
    for (int i = 0; i < kEdits; ++i) {
        const int begin = document.line_start(i);
        document.replace(begin, begin + 3, "");
        document.replace(begin, begin, "barr");
    }
    document.end_step();
    spin(500);
    const long before = resident_mb();
    document.undo();
    EXPECT_LT(resident_mb() - before, 40); // 120 and more, had the view gone along
    EXPECT_EQ(page.text(), text);
    // The view follows the cursor again.
    int third = document.line_start(2);
    told = Told{};
    document.select({third, third});
    EXPECT_EQ(told.cursors, 1);
    gtk_window_set_child(window, nullptr);
    gtk_window_destroy(window);
}

} // namespace
