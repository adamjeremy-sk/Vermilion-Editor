// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the linked scrolling of two views on a real display (the tests skip without one): both
// ways on both axes, the changes that are not moves, bounds, forget().

#include "ui/diff_scroll.h"

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <cstddef>
#include <memory>
#include <string>

#include "diff_pixels.h"
#include "gtkx/signal.h"

namespace {

using diff_pixels::spin_until;
using vermilion::ui::DiffScroll;

bool g_display = false;

// `count` lines "row N " and `width` letters x; no newline after the last, so every row has text.
std::string rows(int count, int width) {
    std::string text;
    for (int n = 0; n < count; ++n) {
        text += (n > 0 ? "\n" : "") + std::string("row ") + std::to_string(n) + " " +
                std::string(static_cast<std::size_t>(width), 'x');
    }
    return text;
}

class DiffScrollTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() { g_display = gtk_init_check(); }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
    }

    void TearDown() override {
        link_.reset(); // before the views it borrows
        if (window_ != nullptr) {
            gtk_window_destroy(GTK_WINDOW(window_));
        }
    }

    // Shows `left` and `right` side by side, each in a view without wrapping in a scrolled window,
    // in a window 400 by 300 pixels, and links the views.
    void open(const std::string& left, const std::string& right) {
        window_ = gtk_window_new();
        gtk_window_set_default_size(GTK_WINDOW(window_), 400, 300);
        GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_box_set_homogeneous(GTK_BOX(row), TRUE);
        const std::string* texts[2] = {&left, &right};
        for (int side = 0; side < 2; ++side) {
            text_[side].load(*texts[side]);
            view_[side] = vermilion::ui::own_view_new(text_[side]);
            vermilion::ui::own_view_set_wrap(view_[side], false);
            GtkWidget* scrolled = gtk_scrolled_window_new();
            gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), view_[side]);
            gtk_widget_set_hexpand(scrolled, TRUE);
            gtk_widget_set_vexpand(scrolled, TRUE);
            gtk_box_append(GTK_BOX(row), scrolled);
        }
        gtk_window_set_child(GTK_WINDOW(window_), row);
        link_ = std::make_unique<DiffScroll>(view_[0], view_[1]);
        gtk_window_present(GTK_WINDOW(window_));
        ASSERT_TRUE(diff_pixels::wait_drawn(row));
        ASSERT_TRUE(spin_until([this] { return end(down(0)) > 0 && end(down(1)) > 0; }));
    }

    GtkAdjustment* down(int side) {
        return gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view_[side]));
    }
    GtkAdjustment* across(int side) {
        return gtk_scrollable_get_hadjustment(GTK_SCROLLABLE(view_[side]));
    }
    double value(GtkAdjustment* adjustment) { return gtk_adjustment_get_value(adjustment); }
    // The largest value of `adjustment`.
    double end(GtkAdjustment* adjustment) {
        return gtk_adjustment_get_upper(adjustment) - gtk_adjustment_get_page_size(adjustment);
    }

    // The top of `row` in view `side`, in the coordinates of its vertical value.
    double top_of(int side, int row) {
        return row * vermilion::ui::own_view_row_height(view_[side]);
    }
    // The row at the top of view `side`.
    int top_row(int side) { return vermilion::ui::own_view_scroll(view_[side]).top().line; }

    // Gives `adjustment` new bounds: from 0 to `upper`, its page size kept, its value kept within.
    void bounds(GtkAdjustment* adjustment, double upper) {
        const double page = gtk_adjustment_get_page_size(adjustment);
        gtk_adjustment_configure(adjustment, value(adjustment), 0.0, upper, page * 0.1, page * 0.9,
                                 page);
    }

    GtkWidget* window_ = nullptr;
    vermilion::OwnText text_[2];
    GtkWidget* view_[2] = {nullptr, nullptr};
    std::unique_ptr<DiffScroll> link_;
};

TEST_F(DiffScrollTest, UpAndDownTheOtherViewShowsTheSameTopRowBothWays) {
    open(rows(200, 30), rows(200, 30));
    EXPECT_EQ(value(down(1)), 0.0);
    gtk_adjustment_set_value(down(0), top_of(0, 60) + 5.0);
    EXPECT_EQ(top_row(1), 60);
    EXPECT_NEAR(value(down(1)), top_of(1, 60) + 5.0, 0.01);
    gtk_adjustment_set_value(down(1), top_of(1, 120));
    EXPECT_EQ(top_row(0), 120);
    EXPECT_NEAR(value(down(0)), top_of(0, 120), 0.01);
    EXPECT_EQ(value(across(0)), 0.0);
    EXPECT_EQ(value(across(1)), 0.0);
}

// Letters of another script are taller, but no row is: the same value is the same row.
TEST_F(DiffScrollTest, TallLettersOnOneSideKeepTheRowsSideBySide) {
    std::string tall;
    for (int row = 0; row < 200; ++row) {
        tall += "\u65e5\u672c\u8a9e \u0639\u0631\u0628\n";
    }
    open(rows(200, 30) + "\n", tall);
    gtk_adjustment_set_value(down(0), top_of(0, 100));
    EXPECT_EQ(top_row(1), 100);
    EXPECT_EQ(value(down(0)), value(down(1)));
    gtk_adjustment_set_value(down(1), end(down(1)));
    EXPECT_EQ(top_row(0), top_row(1));
}

TEST_F(DiffScrollTest, SidewaysTheSameValueAndANarrowerViewStopsAtItsEnd) {
    open(rows(50, 300), rows(50, 60));
    ASSERT_GT(end(across(0)), 1000.0);
    ASSERT_LT(end(across(1)), 1000.0);
    ASSERT_GT(end(across(1)), 50.0);
    gtk_adjustment_set_value(across(0), 1000.0);
    EXPECT_EQ(value(across(1)), end(across(1)));
    EXPECT_EQ(value(across(0)), 1000.0); // the narrower view does not pull it back
    gtk_adjustment_set_value(across(1), 50.0);
    EXPECT_EQ(value(across(0)), 50.0);
    EXPECT_EQ(value(down(0)), 0.0);
    EXPECT_EQ(value(down(1)), 0.0);
}

TEST_F(DiffScrollTest, AChangeOfTheViewThatFollowsLessThanAPixelFromThePositionIsNotAMove) {
    open(rows(200, 300), rows(200, 300));
    gtk_adjustment_set_value(down(0), top_of(0, 60));
    const double left = value(down(0));
    gtk_adjustment_set_value(down(1), value(down(1)) + 0.5); // as GTK rounds an animated value
    EXPECT_EQ(value(down(0)), left);
    gtk_adjustment_set_value(down(1), value(down(1)) + 3.0);
    EXPECT_NEAR(value(down(0)), left + 3.5, 0.01);
    // Every change of the view that moved last is a move, however small.
    gtk_adjustment_set_value(down(1), value(down(1)) + 0.5);
    EXPECT_NEAR(value(down(0)), left + 4.0, 0.01);
    gtk_adjustment_set_value(across(0), 100.0);
    gtk_adjustment_set_value(across(1), 100.4);
    EXPECT_EQ(value(across(0)), 100.0);
    gtk_adjustment_set_value(across(0), 100.6);
    EXPECT_EQ(value(across(1)), 100.6);
    gtk_adjustment_set_value(across(1), 99.6);
    EXPECT_EQ(value(across(0)), 99.6);
}

TEST_F(DiffScrollTest, BoundsThatStopTheViewThatFollowsDoNotPullTheOtherBack) {
    open(rows(200, 300), rows(200, 60));
    gtk_adjustment_set_value(across(0), 1000.0);
    const double narrow = value(across(1));
    bounds(across(1), gtk_adjustment_get_upper(across(1)) - 100.0);
    EXPECT_EQ(value(across(1)), narrow - 100.0);
    EXPECT_EQ(value(across(0)), 1000.0);
    gtk_adjustment_set_value(down(0), top_of(0, 150));
    bounds(down(1), top_of(1, 100));
    EXPECT_LT(value(down(1)), top_of(1, 100));
    EXPECT_EQ(value(down(0)), top_of(0, 150));
}

TEST_F(DiffScrollTest, BoundsThatStopTheViewThatMovedMoveTheOtherWithIt) {
    open(rows(200, 300), rows(200, 300));
    gtk_adjustment_set_value(down(0), top_of(0, 150));
    gtk_adjustment_set_value(across(0), 1000.0);
    bounds(down(0), top_of(0, 100));
    bounds(across(0), 800.0);
    EXPECT_LT(value(down(0)), top_of(0, 100));
    EXPECT_EQ(top_row(1), top_row(0));
    EXPECT_NEAR(value(down(1)), value(down(0)), 0.01);
    EXPECT_EQ(value(across(1)), value(across(0)));
}

TEST_F(DiffScrollTest, TheViewThatFollowsIsSetToThePositionAgainWhenItsBoundsGrow) {
    open(rows(200, 300), rows(200, 60));
    gtk_adjustment_set_value(across(0), 1000.0);
    const double upper = gtk_adjustment_get_upper(across(1));
    bounds(across(1), upper - 100.0);
    bounds(across(1), upper + 2000.0);
    EXPECT_EQ(value(across(1)), 1000.0);
    const double tall = gtk_adjustment_get_upper(down(1));
    gtk_adjustment_set_value(down(0), top_of(0, 150));
    bounds(down(1), top_of(1, 100));
    bounds(down(1), tall);
    EXPECT_EQ(value(down(1)), top_of(1, 150));
}

TEST_F(DiffScrollTest, AValueAViewChangesWhileTheLinkSetsItIsNotPassedBack) {
    open(rows(200, 30), rows(200, 30));
    // Somebody else moves the value that the right view was just given by 5 pixels, once.
    bool armed = true;
    vermilion::gtkx::SignalConnection nudge = vermilion::gtkx::connect<void(GtkAdjustment*)>(
        down(1), "value-changed", [&armed](GtkAdjustment* adjustment) {
            if (armed) {
                armed = false;
                gtk_adjustment_set_value(adjustment, gtk_adjustment_get_value(adjustment) + 5.0);
            }
        });
    gtk_adjustment_set_value(down(0), top_of(0, 60));
    EXPECT_FALSE(armed);
    EXPECT_EQ(value(down(0)), top_of(0, 60));
    EXPECT_EQ(value(down(1)), top_of(1, 60) + 5.0);
}

TEST_F(DiffScrollTest, AfterForgetNewBoundsSetNothingUntilTheNextMove) {
    open(rows(200, 300), rows(200, 60));
    gtk_adjustment_set_value(across(0), 1000.0);
    gtk_adjustment_set_value(down(0), top_of(0, 150));
    const double upper = gtk_adjustment_get_upper(across(1));
    const double tall = gtk_adjustment_get_upper(down(1));
    bounds(across(1), upper - 100.0);
    bounds(down(1), top_of(1, 100));
    link_->forget();
    bounds(across(1), upper + 2000.0);
    bounds(down(1), tall);
    EXPECT_LT(value(across(1)), 1000.0);
    EXPECT_LT(value(down(1)), top_of(1, 100));
    EXPECT_EQ(value(across(0)), 1000.0);
    EXPECT_EQ(value(down(0)), top_of(0, 150));
    // The next move is any change, even one less than a pixel from the position forgotten.
    gtk_adjustment_set_value(down(0), top_of(0, 150) + 0.5);
    EXPECT_NEAR(value(down(1)), top_of(1, 150) + 0.5, 0.01);
    gtk_adjustment_set_value(across(1), value(across(1)) + 10.0);
    EXPECT_EQ(value(across(0)), value(across(1)));
}

// As when a fold is opened in both: each view keeps its own top row, and they stay together.
TEST_F(DiffScrollTest, FoldsThatOpenAboveKeepBothViewsTogether) {
    open(rows(400, 30), rows(400, 30));
    for (GtkWidget* view : view_) {
        vermilion::ui::own_view_layout(view).hide(10, 60);
        gtk_widget_queue_allocate(view);
    }
    ASSERT_TRUE(diff_pixels::wait_drawn(view_[0]));
    gtk_adjustment_set_value(down(0), end(down(0)) - top_of(0, 5));
    ASSERT_TRUE(diff_pixels::wait_drawn(view_[0]));
    const int before = top_row(0);
    ASSERT_EQ(top_row(1), before);
    for (GtkWidget* view : view_) {
        vermilion::ui::own_view_layout(view).show(10, 60);
        gtk_widget_queue_allocate(view);
    }
    ASSERT_TRUE(diff_pixels::wait_drawn(view_[0]));
    ASSERT_TRUE(diff_pixels::wait_drawn(view_[1]));
    EXPECT_EQ(top_row(0), before);
    EXPECT_EQ(top_row(1), before);
    EXPECT_EQ(value(down(0)), value(down(1)));
}

TEST_F(DiffScrollTest, AViewOffTheScreenNeitherMovesNorFollows) {
    open(rows(200, 300), rows(200, 300));
    gtk_widget_set_visible(window_, FALSE); // the views are unmapped
    ASSERT_FALSE(gtk_widget_get_mapped(view_[0]));
    gtk_adjustment_set_value(down(0), top_of(0, 60));
    gtk_adjustment_set_value(across(1), 100.0);
    EXPECT_EQ(value(down(0)), top_of(0, 60));
    EXPECT_EQ(value(down(1)), 0.0);
    EXPECT_EQ(value(across(0)), 0.0);
}

TEST_F(DiffScrollTest, WithoutTheLinkTheViewsScrollAlone) {
    open(rows(200, 300), rows(200, 300));
    link_.reset();
    gtk_adjustment_set_value(down(0), top_of(0, 60));
    gtk_adjustment_set_value(across(1), 100.0);
    EXPECT_EQ(value(down(1)), 0.0);
    EXPECT_EQ(value(across(0)), 0.0);
}

} // namespace
