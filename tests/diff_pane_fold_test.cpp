// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of a diff pane's folds on a real display (the tests skip without one): folded when its text
// is in, the folds tagged in batches, one fold opened, all shown and folded again, a new text, and
// the marker's colours in both looks.

#include "ui/diff_pane.h"

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>
#include <gtksourceview/gtksource.h>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "core/diff_job.h"
#include "core/editor_look.h"
#include "diff_pane_harness.h"
#include "diff_pixels.h"
#include "vermilion_resources.h"

namespace {

using diff_pane_harness::buffer_of;
using diff_pane_harness::report_of;
using diff_pane_harness::run_until;
using diff_pane_harness::Shown;
using diff_pixels::row_place;
using diff_pixels::spin_until;
using vermilion::DiffFold;
using vermilion::DiffReport;
using vermilion::EditorLook;
using vermilion::PaneSide;
using vermilion::ui::DiffPane;

bool g_display = false;

// The test's own cache folder for the scheme files (XDG_CACHE_HOME), as in the pane look tests.
std::string& cache_root() {
    static std::string root;
    return root;
}

class DiffPaneFoldTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        gchar* made = g_dir_make_tmp("vermilion-diff-pane-fold-XXXXXX", nullptr);
        std::unique_ptr<gchar, decltype(&g_free)> folder(made, &g_free);
        if (folder) {
            cache_root() = folder.get();
            g_setenv("XDG_CACHE_HOME", cache_root().c_str(), TRUE);
        }
        g_display = gtk_init_check();
        if (g_display) {
            gtk_source_init();
            vermilion_register_resource();
        }
    }

    static void TearDownTestSuite() {
        std::error_code error;
        std::filesystem::remove_all(cache_root(), error);
    }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
    }
};

// 60 lines with line 20 and line 40 changed: three folds, the rows 1 to 17 behind the marker row 0,
// 26 to 38 behind 25, and 47 to 62 behind 46 (to the end of the text).
DiffReport three_folds() {
    std::string left;
    std::string right;
    for (int n = 0; n < 60; ++n) {
        left += "line " + std::to_string(n) + "\n";
        right += (n == 20 || n == 40 ? "changed " : "line ") + std::to_string(n) + "\n";
    }
    return report_of(left, right);
}

// Fills `pane` with the left side of `report` and waits for its `done`.
void fill(DiffPane& pane, const DiffReport& report) {
    bool done = false;
    pane.show(report.left_text, report.layout, [&done] { done = true; });
    run_until(done);
    ASSERT_TRUE(done);
}

GtkTextView* text_view(DiffPane& pane) {
    return GTK_TEXT_VIEW(pane.view());
}

int height(DiffPane& pane, std::size_t row) {
    int top = 0;
    int high = 0;
    row_place(text_view(pane), static_cast<int>(row), top, high);
    return high;
}

// Waits until the rows of `report`'s folds have the heights they have when the folds `open` are
// open and the others closed: an open fold's marker row has none and its rows have one; a closed
// fold's marker row has one and its rows none, except the last row of the text, which GTK always
// lays out (amendment A13). Rows outside folds have a height. True when they got there.
bool folded_as(DiffPane& pane, const DiffReport& report, const std::vector<bool>& open) {
    const std::size_t rows = report.layout.rows.size();
    return spin_until([&] {
        std::vector<int> want(rows, 1); // 1: a height, 0: none
        for (std::size_t index = 0; index < report.layout.folds.size(); ++index) {
            const DiffFold& fold = report.layout.folds[index];
            want[fold.marker] = open[index] ? 0 : 1;
            for (std::size_t row = fold.begin; row < fold.end; ++row) {
                want[row] = open[index] || row + 1 == rows ? 1 : 0;
            }
        }
        for (std::size_t row = 0; row < rows; ++row) {
            if ((height(pane, row) > 0 ? 1 : 0) != want[row]) {
                return false;
            }
        }
        return true;
    });
}

// The text colour and the colour behind the text of the tag that gives `row` of the buffer shown a
// text colour (the marker tag on a marker row), as "rgb(...)"; empty texts when no tag does.
std::pair<std::string, std::string> marker_colours(DiffPane& pane, std::size_t row) {
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_line(buffer_of(pane), &at, static_cast<int>(row));
    std::pair<std::string, std::string> found;
    GSList* tags = gtk_text_iter_get_tags(&at);
    for (GSList* item = tags; item != nullptr; item = item->next) {
        gboolean set = FALSE;
        GdkRGBA* text = nullptr;
        GdkRGBA* behind = nullptr;
        g_object_get(item->data, "foreground-set", &set, "foreground-rgba", &text,
                     "background-rgba", &behind, nullptr);
        if (set != FALSE && text != nullptr && behind != nullptr) {
            gchar* a = gdk_rgba_to_string(text);
            gchar* b = gdk_rgba_to_string(behind);
            found = {a, b};
            g_free(a);
            g_free(b);
        }
        if (text != nullptr) {
            gdk_rgba_free(text);
        }
        if (behind != nullptr) {
            gdk_rgba_free(behind);
        }
    }
    g_slist_free(tags);
    return found;
}

TEST_F(DiffPaneFoldTest, ATextIsShownWithEveryFoldClosed) {
    const DiffReport report = three_folds();
    ASSERT_EQ(report.layout.folds.size(), 3U);
    ASSERT_EQ(report.layout.folds[2].end, report.layout.rows.size());
    DiffPane pane(PaneSide::Left);
    Shown shown(pane.widget());
    EXPECT_EQ(pane.fold_count(), 0U);
    bool tagged_at_done = false;
    bool done = false;
    pane.show(report.left_text, report.layout, [&] {
        // Every fold is tagged before the buffer is shown: a hidden row is already invisible.
        GtkTextIter at;
        gtk_text_buffer_get_iter_at_line(buffer_of(pane), &at, 30);
        GSList* tags = gtk_text_iter_get_tags(&at);
        for (GSList* item = tags; item != nullptr; item = item->next) {
            gboolean invisible = FALSE;
            g_object_get(item->data, "invisible", &invisible, nullptr);
            tagged_at_done = tagged_at_done || invisible != FALSE;
        }
        g_slist_free(tags);
        done = true;
    });
    EXPECT_EQ(pane.fold_count(), 0U); // not while it fills
    run_until(done);
    ASSERT_TRUE(done);
    EXPECT_TRUE(tagged_at_done);
    EXPECT_EQ(pane.fold_count(), 3U);
    EXPECT_FALSE(pane.folds_shown());
    for (std::size_t index = 0; index < 3; ++index) {
        EXPECT_FALSE(pane.fold_open(index)) << index;
    }
    EXPECT_FALSE(pane.fold_open(3));
    EXPECT_TRUE(folded_as(pane, report, {false, false, false}));
}

TEST_F(DiffPaneFoldTest, TheFoldsAreTaggedInBatchesAfterTheText) {
    // 1,200 changes, one every 12 lines: 1,201 folds of 5 rows or more, after a text that fills
    // in one slice.
    std::string left;
    std::string right;
    for (int n = 0; n < 1200 * 12 + 11; ++n) {
        left += "line " + std::to_string(n) + "\n";
        right += (n % 12 == 11 ? "changed " : "line ") + std::to_string(n) + "\n";
    }
    const DiffReport report = report_of(left, right);
    ASSERT_EQ(report.layout.folds.size(), 1201U);
    ASSERT_LT(report.left_text.size(), vermilion::kDiffFillSlice);
    DiffPane pane(PaneSide::Left);
    // An idle source of the fill's own priority runs once with each of the fill's idle calls.
    int calls = 0;
    std::pair<DiffPane*, int*> counting{&pane, &calls};
    bool done = false;
    pane.show(report.left_text, report.layout, [&done] { done = true; });
    g_idle_add_full(
        G_PRIORITY_DEFAULT_IDLE,
        [](gpointer data) -> gboolean {
            auto* counted = static_cast<std::pair<DiffPane*, int*>*>(data);
            ++*counted->second;
            return counted->first->filling() ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
        },
        &counting, nullptr);
    run_until(done);
    ASSERT_TRUE(done);
    EXPECT_EQ(calls, 4); // the text, then 512, 512 and 177 folds
    EXPECT_EQ(pane.fold_count(), 1201U);
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_line(buffer_of(pane), &at,
                                     static_cast<int>(report.layout.folds[1200].begin));
    GSList* tags = gtk_text_iter_get_tags(&at);
    EXPECT_NE(tags, nullptr); // the last fold is tagged too
    g_slist_free(tags);
}

TEST_F(DiffPaneFoldTest, OpeningAFoldShowsItsRowsAndHidesItsMarker) {
    const DiffReport report = three_folds();
    DiffPane pane(PaneSide::Left);
    Shown shown(pane.widget());
    fill(pane, report);
    pane.open_fold(1);
    EXPECT_TRUE(pane.fold_open(1));
    EXPECT_FALSE(pane.fold_open(0) || pane.fold_open(2));
    EXPECT_FALSE(pane.folds_shown());
    EXPECT_TRUE(folded_as(pane, report, {false, true, false}));
    pane.open_fold(1); // already open: nothing
    pane.open_fold(3); // no such fold: nothing
    pane.open_fold(2);
    EXPECT_TRUE(folded_as(pane, report, {false, true, true}));
}

TEST_F(DiffPaneFoldTest, ShowAllOpensEveryFoldAndFoldingAgainClosesThemAll) {
    const DiffReport report = three_folds();
    DiffPane pane(PaneSide::Left);
    Shown shown(pane.widget());
    fill(pane, report);
    pane.open_fold(0);
    pane.show_all_folds(true);
    EXPECT_TRUE(pane.folds_shown());
    for (std::size_t index = 0; index < 3; ++index) {
        EXPECT_TRUE(pane.fold_open(index)) << index;
    }
    EXPECT_TRUE(folded_as(pane, report, {true, true, true}));
    pane.show_all_folds(false);
    EXPECT_FALSE(pane.folds_shown());
    for (std::size_t index = 0; index < 3; ++index) {
        EXPECT_FALSE(pane.fold_open(index)) << index; // the one opened alone too
    }
    EXPECT_TRUE(folded_as(pane, report, {false, false, false}));
    // Opened after Show All and folding again, a marker has no height (amendment A13).
    pane.open_fold(1);
    EXPECT_TRUE(folded_as(pane, report, {false, true, false}));
}

TEST_F(DiffPaneFoldTest, ANewTextOrClearForgetsTheFolds) {
    const DiffReport report = three_folds();
    DiffPane pane(PaneSide::Left);
    Shown shown(pane.widget());
    fill(pane, report);
    pane.open_fold(1);
    pane.show_all_folds(true);
    fill(pane, report);
    EXPECT_EQ(pane.fold_count(), 3U);
    EXPECT_FALSE(pane.folds_shown());
    EXPECT_FALSE(pane.fold_open(1));
    EXPECT_TRUE(folded_as(pane, report, {false, false, false}));
    pane.clear();
    EXPECT_EQ(pane.fold_count(), 0U);
    EXPECT_FALSE(pane.folds_shown());
    pane.show_all_folds(true); // no folds: nothing
    EXPECT_FALSE(pane.folds_shown());
    pane.open_fold(0);
    EXPECT_FALSE(pane.fold_open(0));
}

TEST_F(DiffPaneFoldTest, TheMarkerColoursFollowTheLook) {
    const DiffReport report = three_folds();
    DiffPane pane(PaneSide::Left);
    Shown shown(pane.widget());
    fill(pane, report);
    // The built-in light colours until apply_look().
    EXPECT_EQ(marker_colours(pane, 25),
              std::make_pair(std::string("rgb(80,80,80)"), std::string("rgb(207,207,207)")));
    EXPECT_EQ(marker_colours(pane, 22).first, ""); // a row of text has none
    EditorLook dark;
    dark.dark = true;
    pane.apply_look(dark);
    EXPECT_EQ(marker_colours(pane, 25),
              std::make_pair(std::string("rgb(180,180,180)"), std::string("rgb(60,60,60)")));
    // A text filled after the look takes its colours...
    fill(pane, report);
    EXPECT_EQ(marker_colours(pane, 0),
              std::make_pair(std::string("rgb(180,180,180)"), std::string("rgb(60,60,60)")));
    // ...and so does one that is filling while the look changes.
    bool done = false;
    pane.show(report.left_text, report.layout, [&done] { done = true; });
    pane.apply_look(EditorLook{});
    run_until(done);
    ASSERT_TRUE(done);
    EXPECT_EQ(marker_colours(pane, 46),
              std::make_pair(std::string("rgb(80,80,80)"), std::string("rgb(207,207,207)")));
}

} // namespace
