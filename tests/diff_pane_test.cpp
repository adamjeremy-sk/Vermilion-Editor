// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the diff pane on a real display (the tests skip without one): its view and buffers,
// the fill of its text in slices, stopping a fill, and the runs of its rows.

#include "ui/code_view.h"
#include "ui/diff_pane.h"
#include "ui/own_view_input.h"

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <cstddef>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "core/diff_fill.h"
#include "core/diff_job.h"
#include "core/diff_rows.h"
#include "diff_pane_harness.h"
#include "diff_pixels.h"
#include "gtkx/object_ptr.h"
#include "ui/diff_colours.h"
#include "ui/font_css.h"

namespace {

using diff_pane_harness::colours_of;
using diff_pane_harness::kLeft;
using diff_pane_harness::kRight;
using diff_pane_harness::report_of;
using diff_pane_harness::run_until;
using diff_pane_harness::Shown;
using diff_pane_harness::text_of;
using diff_pixels::spin;
using vermilion::DiffLayout;
using vermilion::DiffReport;
using vermilion::PaneSide;
using vermilion::ShadeRun;
using vermilion::ui::DiffPaint;
using vermilion::ui::DiffPane;

bool g_display = false;

class DiffPaneTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() { g_display = gtk_init_check(); }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
    }
};

// About `bytes` bytes of numbered lines of 64 bytes, the last one without its LF.
std::string lines_of(std::size_t bytes) {
    std::string text;
    for (std::size_t line = 0; text.size() < bytes; ++line) {
        char row[80];
        std::snprintf(row, sizeof row, "line %07zu %050d\n", line, 0);
        text += row;
    }
    text.pop_back();
    return text;
}

std::string describe(const std::vector<ShadeRun>& runs) {
    std::string out;
    for (const ShadeRun& run : runs) {
        out += std::to_string(static_cast<int>(run.shade)) + ":" + std::to_string(run.begin) + "-" +
               std::to_string(run.end) + " ";
    }
    return out;
}

TEST_F(DiffPaneTest, ANewPaneIsAReadOnlyViewInAScrolledWindow) {
    DiffPane pane(PaneSide::Left);
    ASSERT_TRUE(GTK_IS_SCROLLED_WINDOW(pane.widget()));
    EXPECT_EQ(gtk_scrolled_window_get_child(GTK_SCROLLED_WINDOW(pane.widget())), pane.view());
    EXPECT_TRUE(vermilion::ui::is_own_view(pane.view()));
    EXPECT_FALSE(vermilion::ui::own_view_layout(pane.view()).room().wrap);
    EXPECT_EQ(vermilion::ui::own_view_key(pane.view(), GDK_KEY_x, GDK_NO_MODIFIER_MASK), false);
    EXPECT_TRUE(gtk_widget_has_css_class(pane.view(), vermilion::ui::kEditorFontClass));
    EXPECT_TRUE(gtk_widget_get_hexpand(pane.widget()));
    EXPECT_TRUE(gtk_widget_get_vexpand(pane.widget()));
    GtkPolicyType across = GTK_POLICY_NEVER;
    GtkPolicyType down = GTK_POLICY_NEVER;
    gtk_scrolled_window_get_policy(GTK_SCROLLED_WINDOW(pane.widget()), &across, &down);
    EXPECT_EQ(across, GTK_POLICY_AUTOMATIC);
    EXPECT_EQ(down, GTK_POLICY_AUTOMATIC);
    EXPECT_EQ(pane.text().characters(), 0);
    EXPECT_FALSE(pane.filling());
    const DiffPaint* paint = &pane.paint();
    ASSERT_NE(paint, nullptr);
    EXPECT_TRUE(paint->runs.empty());
    EXPECT_EQ(colours_of(paint->colours),
              colours_of(vermilion::ui::diff_shade_colours(nullptr, false)));
}

TEST_F(DiffPaneTest, ATextHasNothingToUndo) {
    DiffPane pane(PaneSide::Left);
    for (const char* text : {"f(x) {\n  [y];\n}", "another"}) {
        bool done = false;
        pane.show(text, DiffLayout{}, [&done] { done = true; });
        run_until(done);
        EXPECT_EQ(text_of(pane), text);
        EXPECT_FALSE(pane.text().can_undo());
    }
}

TEST_F(DiffPaneTest, TheTextComesAfterShowReturnsNeverDuringIt) {
    DiffPane pane(PaneSide::Right);
    bool done = false;
    int calls = 0;
    pane.show("one\ntwo", DiffLayout{}, [&] {
        done = true;
        ++calls;
    });
    EXPECT_EQ(calls, 0);
    EXPECT_TRUE(pane.filling());
    EXPECT_EQ(pane.text().characters(), 0);
    run_until(done);
    EXPECT_EQ(calls, 1);
    EXPECT_FALSE(pane.filling());
    EXPECT_EQ(text_of(pane), "one\ntwo");
    spin(100);
    EXPECT_EQ(calls, 1);
}

TEST_F(DiffPaneTest, AnEmptyTextIsDoneLaterToo) {
    DiffPane pane(PaneSide::Left);
    bool done = false;
    pane.show("", DiffLayout{}, [&done] { done = true; });
    EXPECT_FALSE(done);
    EXPECT_TRUE(pane.filling());
    run_until(done);
    EXPECT_TRUE(done);
    EXPECT_FALSE(pane.filling());
    EXPECT_EQ(pane.text().characters(), 0);
}

TEST_F(DiffPaneTest, TheTextIsShownExactlyAsGiven) {
    // Several bytes to a character, tabs, a line longer than a slice and an empty last row.
    const std::string text = "Gr\xC3\xBC\xC3\x9F"
                             "e \xE4\xB8\x96\xE7\x95\x8C\n\ta\tb \n" +
                             std::string(300 * 1024, 'x') + "\nlast\n";
    DiffPane pane(PaneSide::Left);
    bool done = false;
    pane.show(text, DiffLayout{}, [&done] { done = true; });
    run_until(done);
    ASSERT_TRUE(done);
    EXPECT_EQ(text_of(pane), text);
    EXPECT_EQ(diff_pane_harness::lines_of(pane), 5);
}

TEST_F(DiffPaneTest, ALargeTextIsShownAtOnceAndQuickly) {
    const std::string text = lines_of(20 * 1024 * 1024);
    DiffPane pane(PaneSide::Left);
    bool done = false;
    pane.show(text, DiffLayout{}, [&done] { done = true; });
    const gint64 begin = g_get_monotonic_time();
    run_until(done);
    ASSERT_TRUE(done);
    EXPECT_LT(g_get_monotonic_time() - begin, G_USEC_PER_SEC); // some 100 ms
    EXPECT_EQ(text_of(pane), text);
}

TEST_F(DiffPaneTest, ASecondShowStopsTheFirstFill) {
    DiffPane pane(PaneSide::Left);
    int first = 0;
    int second = 0;
    bool done = false;
    pane.show(lines_of(1024 * 1024), DiffLayout{}, [&first] { ++first; });
    ASSERT_TRUE(pane.filling());
    pane.show("second", DiffLayout{}, [&] {
        ++second;
        done = true;
    });
    run_until(done);
    spin(200);
    EXPECT_EQ(first, 0);
    EXPECT_EQ(second, 1);
    EXPECT_EQ(text_of(pane), "second");
}

TEST_F(DiffPaneTest, ADoneThatShowsAgainGetsItsTextShown) {
    DiffPane pane(PaneSide::Right);
    int first = 0;
    int second = 0;
    bool first_done = false;
    bool done = false;
    pane.show("first", DiffLayout{}, [&] {
        ++first;
        first_done = true;
        pane.show("second", DiffLayout{}, [&] {
            ++second;
            done = true;
        });
    });
    run_until(first_done);
    EXPECT_TRUE(pane.filling());
    EXPECT_EQ(pane.text().characters(), 0);
    run_until(done);
    spin(100);
    EXPECT_EQ(first, 1);
    EXPECT_EQ(second, 1);
    EXPECT_FALSE(pane.filling());
    EXPECT_EQ(text_of(pane), "second");
}

TEST_F(DiffPaneTest, ClearDropsATextThatWaitsAndEmptiesThePane) {
    DiffPane pane(PaneSide::Left);
    int calls = 0;
    pane.show(lines_of(1024 * 1024), DiffLayout{}, [&calls] { ++calls; });
    pane.clear();
    EXPECT_FALSE(pane.filling());
    spin(200);
    EXPECT_EQ(calls, 0);
    EXPECT_EQ(pane.text().characters(), 0);
    // A filled pane: clear() takes away its text and its colours.
    const DiffReport report = report_of(kLeft, kRight);
    bool done = false;
    pane.show(report.left_text, report.layout, [&done] { done = true; });
    run_until(done);
    ASSERT_FALSE(pane.paint().runs.empty());
    pane.clear();
    EXPECT_EQ(pane.text().characters(), 0);
    EXPECT_TRUE(pane.paint().runs.empty());
}

TEST_F(DiffPaneTest, APaneDestroyedDuringAFillCallsNothing) {
    auto pane = std::make_unique<DiffPane>(PaneSide::Left);
    int calls = 0;
    pane->show(lines_of(1024 * 1024), DiffLayout{}, [&calls] { ++calls; });
    pane.reset();
    spin(300);
    EXPECT_EQ(calls, 0);
}

TEST_F(DiffPaneTest, AViewThatOutlivesItsPaneIsEmpty) {
    auto pane = std::make_unique<DiffPane>(PaneSide::Left);
    Shown shown(pane->widget());
    GtkWidget* view = pane->view(); // the window keeps it alive
    const DiffReport report = report_of(kLeft, kRight);
    bool done = false;
    pane->show(report.left_text, report.layout, [&done] { done = true; });
    run_until(done);
    spin(100);
    pane.reset();
    EXPECT_EQ(vermilion::ui::own_view_layout(view).lines(), 1);
    EXPECT_EQ(vermilion::ui::own_view_gutter(view), nullptr);
    ASSERT_TRUE(diff_pixels::wait_drawn(view));
    EXPECT_TRUE(vermilion::ui::own_view_key(view, GDK_KEY_a, GDK_CONTROL_MASK));
}

TEST_F(DiffPaneTest, TheRunsOfTheRowsArePaintedOnlyOnceTheTextIsIn) {
    const DiffReport report = report_of(kLeft, kRight);
    ASSERT_EQ(report.kind, vermilion::ReportKind::Different);
    for (const PaneSide side : {PaneSide::Left, PaneSide::Right}) {
        DiffPane pane(side);
        bool done = false;
        pane.show(side == PaneSide::Left ? report.left_text : report.right_text, report.layout,
                  [&done] { done = true; });
        const DiffPaint* paint = &pane.paint();
        EXPECT_TRUE(paint->runs.empty());
        run_until(done);
        ASSERT_TRUE(done);
        const std::vector<ShadeRun> wanted = vermilion::shade_runs(report.layout, side);
        ASSERT_FALSE(wanted.empty());
        EXPECT_EQ(describe(paint->runs), describe(wanted));
        EXPECT_EQ(static_cast<std::size_t>(diff_pane_harness::lines_of(pane)),
                  report.layout.rows.size());
    }
}

TEST_F(DiffPaneTest, TheCursorIsAtTheStartOfTheText) {
    DiffPane pane(PaneSide::Left);
    bool done = false;
    pane.show("a\nb\nc", DiffLayout{}, [&done] { done = true; });
    run_until(done);
    EXPECT_EQ(pane.text().selection().cursor, 0);
    EXPECT_TRUE(pane.text().selection().empty());
}

} // namespace
