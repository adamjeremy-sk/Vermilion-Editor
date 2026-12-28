// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the view of our own text on a real display (they skip without one): what stands at its
// top through scrolling, edits and other widths, and that it draws.

#include "ui/own_view.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <string>

#include "diff_pixels.h"

namespace {

using vermilion::OwnText;
using vermilion::TextLayout;
using vermilion::ui::own_view_layout;
using vermilion::ui::own_view_new;
using vermilion::ui::own_view_row_height;
using vermilion::ui::own_view_set_wrap;
using vermilion::ui::own_view_top;

bool g_display = false;

std::string many_lines(int count) {
    std::string text;
    for (int i = 0; i < count; ++i) {
        text += std::to_string(i);
        text += i % 3 == 0 ? " is a line that is so long that it has to be wrapped in a window as "
                             "narrow as this one is, more than once\n"
                           : " short\n";
    }
    return text;
}

class Shown {
public:
    explicit Shown(const std::string& start, bool wrap = true) {
        text.load(start);
        window_ = gtk_window_new();
        gtk_window_set_default_size(GTK_WINDOW(window_), 400, 300);
        scrolled_ = gtk_scrolled_window_new();
        view = own_view_new(text);
        own_view_set_wrap(view, wrap);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_), view);
        gtk_window_set_child(GTK_WINDOW(window_), scrolled_);
        gtk_window_present(GTK_WINDOW(window_));
        diff_pixels::wait_drawn(view);
    }
    ~Shown() { gtk_window_destroy(GTK_WINDOW(window_)); }
    Shown(const Shown&) = delete;
    Shown& operator=(const Shown&) = delete;

    GtkAdjustment* down() const {
        return gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scrolled_));
    }
    GtkAdjustment* across() const {
        return gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(scrolled_));
    }
    double end() const {
        return gtk_adjustment_get_upper(down()) - gtk_adjustment_get_page_size(down());
    }
    void scroll_by(double distance) const {
        gtk_adjustment_set_value(down(), gtk_adjustment_get_value(down()) + distance);
        diff_pixels::wait_drawn(view);
    }
    double rows_above_top() const {
        const TextLayout::Row top = own_view_top(view);
        return static_cast<double>(own_view_layout(view).rows_above(top.line) + top.row);
    }
    // The bar is where the view is: less than a row further, which waits for the next step.
    void expect_together() const {
        const double height = own_view_row_height(view);
        const double page = gtk_adjustment_get_page_size(down());
        const double rest = gtk_adjustment_get_value(down()) - rows_above_top() * height;
        EXPECT_GE(rest, -0.01);
        EXPECT_LT(rest, height);
        // At the end the last row is wholly in view.
        const auto rows = static_cast<double>(own_view_layout(view).rows());
        EXPECT_NEAR(end(), std::max(0.0, rows - std::floor(page / height)) * height, 0.01);
        EXPECT_LE(gtk_adjustment_get_value(down()), end() + 0.01);
    }

    OwnText text;
    GtkWidget* view = nullptr;

private:
    GtkWidget* window_ = nullptr;
    GtkWidget* scrolled_ = nullptr;
};

TEST(OwnViewTest, ItScrollsByWholeRowsAndLosesNoSmallStep) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    const Shown shown(many_lines(3000));
    const double height = own_view_row_height(shown.view);
    // A touchpad's steps of a third of a row add up.
    for (int i = 0; i < 7; ++i) {
        shown.scroll_by(height / 3 + 0.01);
    }
    EXPECT_EQ(shown.rows_above_top(), 2);
    std::mt19937 random(1);
    for (int i = 0; i < 60; ++i) {
        // What is in view moves by just as many rows, whatever was guessed above it.
        const TextLayout::Row before = own_view_top(shown.view);
        const double rest =
            gtk_adjustment_get_value(shown.down()) - shown.rows_above_top() * height;
        const double distance = static_cast<double>(random() % 400) - 180;
        shown.scroll_by(distance);
        shown.expect_together();
        const TextLayout::Row after = own_view_top(shown.view);
        if (after.line > 0 || after.row > 0) {
            const auto rows = static_cast<int>(std::floor((rest + distance) / height));
            const TextLayout::Row there = own_view_layout(shown.view).moved(before, rows);
            EXPECT_EQ(after.line, there.line) << "round " << i;
            EXPECT_EQ(after.row, there.row) << "round " << i;
        }
        if (i % 15 == 14) { // a jump
            gtk_adjustment_set_value(shown.down(), shown.end() * (random() % 100) / 100);
            diff_pixels::wait_drawn(shown.view);
            shown.expect_together();
        }
    }
}

TEST(OwnViewTest, TheEndAndTheStartAreReached) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    const Shown shown(many_lines(5000));
    for (int i = 0; i < 3; ++i) { // the end moves while the last lines are measured
        gtk_adjustment_set_value(shown.down(), shown.end());
        diff_pixels::wait_drawn(shown.view);
    }
    shown.expect_together();
    EXPECT_NEAR(gtk_adjustment_get_value(shown.down()), shown.end(), 0.01);
    gtk_adjustment_set_value(shown.down(), 0);
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(own_view_top(shown.view).line, 0);
    EXPECT_EQ(own_view_top(shown.view).row, 0);
}

TEST(OwnViewTest, WhatIsAtTheTopStaysThroughEditsAboveIt) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    Shown shown(many_lines(2000));
    shown.scroll_by(6000);
    const auto top_text = [&shown] {
        const TextLayout::Row row = own_view_top(shown.view);
        const int start = shown.text.line_start(row.line) +
                          own_view_layout(shown.view).line(row.line)->row_start(row.row);
        return shown.text.piece(start, start + 12);
    };
    const std::string before = top_text();
    shown.text.replace(0, 0, "some\nmore\nlines\n");
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(top_text(), before);
    shown.expect_together();
    shown.text.replace(0, shown.text.line_start(50), "");
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(top_text(), before);
    shown.text.undo();
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(top_text(), before);
    own_view_layout(shown.view).hide(3, 20);
    gtk_widget_queue_allocate(shown.view);
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(top_text(), before);
    shown.expect_together();
    // Nearly all of it goes: no empty room is left where text could be.
    shown.text.replace(200, shown.text.characters(), "");
    diff_pixels::wait_drawn(shown.view);
    shown.expect_together();
    EXPECT_EQ(own_view_top(shown.view).line, 0);
}

TEST(OwnViewTest, WithoutWrappingItScrollsAcrossToTheLongestLine) {
    if (!g_display) {
        GTEST_SKIP() << "no display";
    }
    Shown shown("short\n" + std::string(500, 'm') + "\nshort", false);
    const double upper = gtk_adjustment_get_upper(shown.across());
    EXPECT_GE(upper, own_view_layout(shown.view).line(1)->right(0));
    gtk_adjustment_set_value(shown.across(), 700);
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(gtk_adjustment_get_value(shown.across()), 700);
    own_view_set_wrap(shown.view, true);
    diff_pixels::wait_drawn(shown.view);
    EXPECT_EQ(gtk_adjustment_get_value(shown.across()), 0);
    EXPECT_GT(own_view_layout(shown.view).line(1)->rows(), 5);
    shown.expect_together();
}

} // namespace

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    g_display = gtk_init_check() != FALSE;
    return RUN_ALL_TESTS();
}
