// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the status bar's buttons, whose labels are built anew only when they change, and for
// the word count: its panel and the Statistics window.

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <optional>
#include <string>

#include "core/text_words.h"
#include "test_resource.h"
#include "ui/statistics_window.h"
#include "ui/status_bar.h"

namespace {

using vermilion::ui::CursorStatus;
using vermilion::ui::StatusBar;

// The first label with this text below `widget`, or nullptr.
GtkWidget* label_with(GtkWidget* widget, const std::string& text) {
    if (GTK_IS_LABEL(widget) && text == gtk_label_get_text(GTK_LABEL(widget))) {
        return widget;
    }
    for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
         child = gtk_widget_get_next_sibling(child)) {
        if (GtkWidget* found = label_with(child, text)) {
            return found;
        }
    }
    return nullptr;
}

// The label that the menu button with this text shows (its menu has labels of its own), or nullptr.
GtkWidget* button_label(const StatusBar& bar, const std::string& text) {
    for (GtkWidget* child = gtk_widget_get_first_child(bar.widget()); child != nullptr;
         child = gtk_widget_get_next_sibling(child)) {
        if (GTK_IS_MENU_BUTTON(child) &&
            g_strcmp0(gtk_menu_button_get_label(GTK_MENU_BUTTON(child)), text.c_str()) == 0) {
            return label_with(gtk_widget_get_first_child(child), text);
        }
    }
    return nullptr;
}

CursorStatus status_of(const std::string& encoding, int line) {
    CursorStatus status;
    status.language = "C++";
    status.encoding = encoding;
    status.line_ending = "LF";
    status.line = line;
    status.column = 1;
    return status;
}

// The status bar is told of every move of the cursor, thousands of times in one Undo.
TEST(StatusBarTest, AMoveOfTheCursorLeavesTheMenuButtonsAlone) {
    if (!gtk_init_check()) {
        GTEST_SKIP() << "no display";
    }
    test_resource::register_once(); // the buttons' menus
    StatusBar bar;
    bar.show_document(status_of("UTF-8", 1));
    GtkWidget* encoding = button_label(bar, "UTF-8");
    GtkWidget* ending = button_label(bar, "LF");
    ASSERT_NE(encoding, nullptr);
    ASSERT_NE(ending, nullptr);
    bar.show_document(status_of("UTF-8", 2));
    EXPECT_NE(label_with(bar.widget(), "Ln 2, Col 1"), nullptr);
    EXPECT_EQ(button_label(bar, "UTF-8"), encoding);
    EXPECT_EQ(button_label(bar, "LF"), ending);
    bar.show_document(status_of("UTF-16 LE", 2));
    EXPECT_NE(button_label(bar, "UTF-16 LE"), nullptr);
    EXPECT_EQ(button_label(bar, "UTF-8"), nullptr);
}

// What was true of another tab, or of an earlier command, does not stay for hours.
TEST(StatusBarTest, AMessageGoesAfterAWhile) {
    if (!gtk_init_check()) {
        GTEST_SKIP() << "no display";
    }
    test_resource::register_once();
    StatusBar bar;
    const auto wait = [](unsigned ms) {
        const gint64 end = g_get_monotonic_time() + static_cast<gint64>(ms) * 1000;
        while (g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(1000);
        }
    };
    bar.set_message_ms(100, 40);
    bar.show_message("one");
    wait(50);
    bar.show_message("two");
    wait(70);
    EXPECT_NE(label_with(bar.widget(), "two"), nullptr) << "its own time, not the first one's";
    wait(60);
    EXPECT_EQ(label_with(bar.widget(), "two"), nullptr);
    bar.show_message("a failure", true);
    wait(150);
    EXPECT_NE(label_with(bar.widget(), "a failure"), nullptr);
    // Another one comes over it: it is back once, and the next one ends it.
    bar.show_message("opened");
    EXPECT_EQ(label_with(bar.widget(), "a failure"), nullptr);
    wait(150);
    EXPECT_NE(label_with(bar.widget(), "a failure"), nullptr);
    bar.show_message("saved");
    wait(150);
    EXPECT_EQ(label_with(bar.widget(), "a failure"), nullptr);
    // One that is true no more goes, shown or not.
    bar.show_message("a failure", true);
    bar.end_message("another");
    EXPECT_NE(label_with(bar.widget(), "a failure"), nullptr);
    bar.end_message("a failure");
    EXPECT_EQ(label_with(bar.widget(), "a failure"), nullptr);
    // Two of them, and the word of a file that opened: both are there again after it.
    bar.show_message("a failure.", true);
    bar.show_message("another.", true);
    EXPECT_NE(label_with(bar.widget(), "a failure. another."), nullptr);
    bar.show_message("opened");
    wait(80);
    EXPECT_NE(label_with(bar.widget(), "a failure. another."), nullptr);
    bar.end_message("a failure.");
    EXPECT_NE(label_with(bar.widget(), "another."), nullptr);
    bar.show_message("news", true); // the other was read
    EXPECT_NE(label_with(bar.widget(), "news"), nullptr);
    bar.end_message("news");
    bar.show_message("a failure", true);
    bar.show_message("opened");
    bar.end_message("a failure");
    EXPECT_NE(label_with(bar.widget(), "opened"), nullptr);
    wait(150);
    EXPECT_EQ(label_with(bar.widget(), "a failure"), nullptr);
}

// LB-47: hidden until there is a count; a selection is counted beside the whole text.
TEST(StatusBarTest, TheWordCountShowsWhatIsCounted) {
    if (!gtk_init_check()) {
        GTEST_SKIP() << "no display";
    }
    test_resource::register_once();
    StatusBar bar;
    bar.show_document(status_of("UTF-8", 1));
    EXPECT_EQ(button_label(bar, "1 word"), nullptr);
    vermilion::TextCount all;
    all.words = 1204;
    all.characters = 7000;
    all.lines = 1;
    vermilion::TextCount part;
    part.words = 35;
    part.characters = 1;
    part.lines = 2;
    bar.show_counts(all, std::nullopt);
    GtkWidget* count = button_label(bar, "1,204 words");
    ASSERT_NE(count, nullptr);
    GtkWidget* button = gtk_widget_get_ancestor(count, GTK_TYPE_MENU_BUTTON);
    EXPECT_TRUE(gtk_widget_get_visible(button));
    bar.show_counts(all, part);
    EXPECT_NE(button_label(bar, "35 of 1,204 words"), nullptr);
    bar.show_counts(std::nullopt, std::nullopt);
    EXPECT_FALSE(gtk_widget_get_visible(button));
    bar.show_counts(all, std::nullopt);
    bar.show_no_document();
    EXPECT_FALSE(gtk_widget_get_visible(button));
}

// The numbers of the Statistics window, in the order of its rows.
TEST(StatisticsWindowTest, ItShowsTheTextAndTheSelectionAndClosesWithoutGoing) {
    if (!gtk_init_check()) {
        GTEST_SKIP() << "no display";
    }
    GtkWindow* parent = GTK_WINDOW(gtk_window_new());
    int closed = 0;
    vermilion::ui::StatisticsWindow window(parent, [&closed] { ++closed; });
    GtkWidget* top = GTK_WIDGET(window.window());
    EXPECT_FALSE(window.is_open());
    window.open();
    EXPECT_TRUE(window.is_open());
    window.show("notes.txt", std::nullopt, std::nullopt); // not counted yet
    EXPECT_NE(label_with(top, "notes.txt"), nullptr);
    EXPECT_NE(label_with(top, "\u2026"), nullptr);
    vermilion::TextCount all;
    all.words = 1204;
    all.characters = 7001;
    all.lines = 12;
    vermilion::TextCount part;
    part.words = 35;
    window.show("notes.txt", all, part);
    for (const char* text : {"1,204", "7,001", "12", "35"}) {
        EXPECT_NE(label_with(top, text), nullptr) << text;
    }
    window.show("", std::nullopt, std::nullopt);
    EXPECT_NE(label_with(top, "No document"), nullptr);
    EXPECT_EQ(label_with(top, "1,204"), nullptr);
    window.close();
    window.close();
    EXPECT_FALSE(window.is_open());
    EXPECT_EQ(closed, 1);
    window.open();
    EXPECT_TRUE(window.is_open());
    gtk_window_destroy(parent);
}

} // namespace
