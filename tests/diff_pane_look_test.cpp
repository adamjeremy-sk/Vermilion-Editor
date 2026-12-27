// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the look of the diff pane on a real display (the tests skip without one): the scheme
// on its buffers, its tab width, and the scheme's colours painted across its rows.

#include "ui/code_view.h"
#include "ui/diff_pane.h"

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include "core/diff_fill.h"
#include "core/diff_job.h"
#include "core/editor_look.h"
#include "diff_pane_harness.h"
#include "diff_pixels.h"
#include "test_resource.h"
#include "ui/diff_colours.h"
#include "ui/diff_text_view.h"
#include "ui/editor_scheme.h"
#include "ui/text_colours.h"

namespace {

using vermilion::StyleScheme;
namespace fs = std::filesystem;
using diff_pane_harness::buffer_of;
using diff_pane_harness::colours_of;
using diff_pane_harness::hex;
using diff_pane_harness::kLeft;
using diff_pane_harness::kRight;
using diff_pane_harness::report_of;
using diff_pane_harness::run_until;
using diff_pane_harness::Shown;
using vermilion::DiffLayout;
using vermilion::DiffReport;
using vermilion::EditorLook;
using vermilion::PaneSide;
using vermilion::RowShade;
using vermilion::ui::diff_shade_colours;
using vermilion::ui::diff_text_view_paint;
using vermilion::ui::DiffPaint;
using vermilion::ui::DiffPane;
using vermilion::ui::editor_scheme;

bool g_display = false;

// The test's own cache folder: XDG_CACHE_HOME points here before GLib is asked for the cache
// folder, so the scheme files never go into the real cache of the person who runs the tests.
std::string& cache_root() {
    static std::string root;
    return root;
}

class DiffPaneLookTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        gchar* made = g_dir_make_tmp("vermilion-diff-pane-XXXXXX", nullptr);
        std::unique_ptr<gchar, decltype(&g_free)> folder(made, &g_free);
        if (folder) {
            cache_root() = folder.get();
            g_setenv("XDG_CACHE_HOME", cache_root().c_str(), TRUE);
        }
        g_display = gtk_init_check();
        if (g_display) {
            test_resource::register_once();
        }
    }

    static void TearDownTestSuite() {
        std::error_code error;
        fs::remove_all(cache_root(), error);
    }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
    }
};

std::string scheme_of(GtkTextBuffer* buffer) {
    const StyleScheme* scheme = vermilion::ui::TextColours::of(buffer).scheme();
    return scheme != nullptr ? scheme->id() : "(none)";
}

EditorLook look_of(bool dark, int tab_width = 4) {
    EditorLook look;
    look.dark = dark;
    look.tab_width = tab_width;
    return look;
}

TEST_F(DiffPaneLookTest, TheSchemeOfTheLookIsOnEveryBuffer) {
    DiffPane pane(PaneSide::Left);
    pane.apply_look(look_of(false));
    EXPECT_EQ(scheme_of(buffer_of(pane)), "vermilion-classic");
    bool done = false;
    pane.show("text", DiffLayout{}, [&done] { done = true; });
    // The look changes during the fill: the empty buffer and the one being filled get it.
    pane.apply_look(look_of(true));
    EXPECT_EQ(scheme_of(buffer_of(pane)), "vermilion-classic-dark");
    run_until(done);
    EXPECT_EQ(scheme_of(buffer_of(pane)), "vermilion-classic-dark");
    // The buffer shown gets a new look.
    pane.apply_look(look_of(false));
    EXPECT_EQ(scheme_of(buffer_of(pane)), "vermilion-classic");
    // A buffer made after the look was set has it.
    done = false;
    pane.show("again", DiffLayout{}, [&done] { done = true; });
    EXPECT_EQ(scheme_of(buffer_of(pane)), "vermilion-classic");
    run_until(done);
    EXPECT_EQ(scheme_of(buffer_of(pane)), "vermilion-classic");
}

TEST_F(DiffPaneLookTest, TheLookGivesTheTabWidthButNeverTheCurrentLineBand) {
    DiffPane pane(PaneSide::Right);
    EditorLook look = look_of(false, 8);
    look.highlight_current_line = true;
    pane.apply_look(look);
    EXPECT_EQ(vermilion::ui::CodeView::of(pane.view()).tab_width(), 8);
    EXPECT_FALSE(vermilion::ui::CodeView::of(pane.view()).current_line());
    pane.apply_look(look_of(false, 4));
    EXPECT_EQ(vermilion::ui::CodeView::of(pane.view()).tab_width(), 4);
}

TEST_F(DiffPaneLookTest, TheLookNeverGivesAutoIndent) {
    DiffPane pane(PaneSide::Left);
    EditorLook look = look_of(false);
    look.auto_indent = true;
    pane.apply_look(look);
    EXPECT_FALSE(vermilion::ui::CodeView::of(pane.view()).auto_indent());
}

TEST_F(DiffPaneLookTest, ThePaintHasTheColoursOfTheLook) {
    DiffPane pane(PaneSide::Left);
    const DiffPaint* paint = diff_text_view_paint(pane.view());
    ASSERT_NE(paint, nullptr);
    pane.apply_look(look_of(true));
    EXPECT_EQ(colours_of(paint->colours),
              colours_of(diff_shade_colours(editor_scheme(true).get(), true)));
    EXPECT_EQ(hex(paint->colours[static_cast<std::size_t>(RowShade::Removed)]), "#662B2BFF");
    pane.apply_look(look_of(false));
    EXPECT_EQ(colours_of(paint->colours),
              colours_of(diff_shade_colours(editor_scheme(false).get(), false)));
    EXPECT_EQ(hex(paint->colours[static_cast<std::size_t>(RowShade::Removed)]), "#FFC8C8FF");
}

// The colour in the middle of each of the 18 rows of the report's pane on `side`, at 3 pixels
// from the right edge, with the look `dark`.
std::vector<std::string> painted_rows(PaneSide side, bool dark) {
    const DiffReport report = report_of(kLeft, kRight);
    DiffPane pane(side);
    pane.apply_look(look_of(dark));
    Shown shown(pane.widget());
    bool done = false;
    pane.show(side == PaneSide::Left ? report.left_text : report.right_text, report.layout,
              [&done] { done = true; });
    run_until(done);
    diff_pixels::wait_drawn(pane.view());
    std::vector<std::string> rows;
    for (int row = 0; row < 18; ++row) {
        rows.push_back(diff_pixels::row_pixel(GTK_TEXT_VIEW(pane.view()), -3, row));
    }
    return rows;
}

TEST_F(DiffPaneLookTest, TheRowsArePaintedInTheLightColours) {
    const std::vector<std::string> left = painted_rows(PaneSide::Left, false);
    ASSERT_EQ(left.size(), 18U);
    EXPECT_EQ(left[0], "#CFCFCF");
    EXPECT_EQ(left[14], "#FFEC9E");
    EXPECT_EQ(left[15], "#FFC8C8");
    EXPECT_EQ(left[17], "#E2E2E2");
    EXPECT_EQ(left[16], left[12]);
    EXPECT_NE(left[16], left[15]);
    const std::vector<std::string> right = painted_rows(PaneSide::Right, false);
    ASSERT_EQ(right.size(), 18U);
    EXPECT_EQ(right[0], "#CFCFCF");
    EXPECT_EQ(right[14], "#FFEC9E");
    EXPECT_EQ(right[15], "#E2E2E2");
    EXPECT_EQ(right[17], "#C8F0C8");
    EXPECT_EQ(right[16], left[12]);
}

TEST_F(DiffPaneLookTest, TheRowsArePaintedInTheDarkColours) {
    const std::vector<std::string> left = painted_rows(PaneSide::Left, true);
    ASSERT_EQ(left.size(), 18U);
    EXPECT_EQ(left[0], "#3C3C3C");
    EXPECT_EQ(left[14], "#5A4F1A");
    EXPECT_EQ(left[15], "#662B2B");
    EXPECT_EQ(left[17], "#2C2C2C");
    EXPECT_EQ(left[16], left[12]);
    EXPECT_NE(left[16], left[15]);
    const std::vector<std::string> right = painted_rows(PaneSide::Right, true);
    ASSERT_EQ(right.size(), 18U);
    EXPECT_EQ(right[0], "#3C3C3C");
    EXPECT_EQ(right[14], "#5A4F1A");
    EXPECT_EQ(right[15], "#2C2C2C");
    EXPECT_EQ(right[17], "#245A2E");
    EXPECT_EQ(right[16], left[12]);
}

} // namespace
