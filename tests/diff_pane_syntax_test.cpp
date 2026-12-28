// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of a diff pane's syntax colouring on a real display (the tests skip without one): the
// language from a file's name, set once the text is in, kept for later texts, and the marker
// rows keeping their own colour over it.

#include "ui/diff_pane.h"

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include "core/diff_job.h"
#include "core/editor_look.h"
#include "diff_pane_harness.h"
#include "gtkx/signal.h"
#include "test_resource.h"
#include "ui/diff_colours.h"
#include "ui/editor_scheme.h"

namespace {

using diff_pane_harness::hex;
using diff_pane_harness::language_of;
using diff_pane_harness::report_of;
using diff_pane_harness::run_until;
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

class DiffPaneSyntaxTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        gchar* made = g_dir_make_tmp("vermilion-diff-pane-syntax-XXXXXX", nullptr);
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
        std::filesystem::remove_all(cache_root(), error);
    }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
    }
};

// Fills `pane` with `text` (no folds) and waits for its `done`.
void fill(DiffPane& pane, const std::string& text) {
    const DiffReport report = report_of(text, text);
    bool done = false;
    pane.show(report.left_text, report.layout, [&done] { done = true; });
    run_until(done);
    ASSERT_TRUE(done);
}

// The colour of the first letter of a row, as "#RRGGBBAA"; empty when it has the text's.
std::string text_colour_of(DiffPane& pane, std::size_t row) {
    PangoAttrList* list = pane.letters_of(static_cast<int>(row));
    if (list == nullptr) {
        return "";
    }
    std::string found;
    GSList* all = pango_attr_list_get_attributes(list);
    for (GSList* item = all; item != nullptr; item = item->next) {
        auto* one = static_cast<PangoAttribute*>(item->data);
        const PangoAttrColor* colour = pango_attribute_as_color(one);
        if (colour != nullptr && one->klass->type == PANGO_ATTR_FOREGROUND &&
            one->start_index == 0) {
            found = hex(GdkRGBA{static_cast<float>(colour->color.red) / 65535.0F,
                                static_cast<float>(colour->color.green) / 65535.0F,
                                static_cast<float>(colour->color.blue) / 65535.0F, 1.0F});
        }
        pango_attribute_destroy(one);
    }
    g_slist_free(all);
    pango_attr_list_unref(list);
    return found;
}

TEST_F(DiffPaneSyntaxTest, PlainTextUntilAFileIsGiven) {
    DiffPane pane(PaneSide::Left);
    fill(pane, "int main() {}\n");
    EXPECT_EQ(language_of(pane), "");
}

TEST_F(DiffPaneSyntaxTest, TheLanguageComesFromTheFileName) {
    DiffPane pane(PaneSide::Left);
    pane.set_syntax_file("main.cpp");
    fill(pane, "int main() {}\n");
    EXPECT_EQ(language_of(pane), "cpp");
    pane.set_syntax_file("/somewhere/else/CMakeLists.txt");
    fill(pane, "project(a)\n");
    EXPECT_EQ(language_of(pane), "cmake");
}

TEST_F(DiffPaneSyntaxTest, ANameWithoutALanguageIsPlainText) {
    DiffPane pane(PaneSide::Right);
    pane.set_syntax_file("main.cpp");
    fill(pane, "int main() {}\n");
    ASSERT_EQ(language_of(pane), "cpp");
    pane.set_syntax_file("notes.txt");
    fill(pane, "some notes\n");
    EXPECT_EQ(language_of(pane), "");
    pane.set_syntax_file("main.cpp");
    pane.set_syntax_file("/a/folder/");
    fill(pane, "int main() {}\n");
    EXPECT_EQ(language_of(pane), "");
}

TEST_F(DiffPaneSyntaxTest, AnEmptyNameIsPlainText) {
    DiffPane pane(PaneSide::Left);
    pane.set_syntax_file("main.cpp");
    pane.set_syntax_file("");
    fill(pane, "int main() {}\n");
    EXPECT_EQ(language_of(pane), "");
}

TEST_F(DiffPaneSyntaxTest, TheTextShownKeepsItsLanguageAndLaterTextsTakeTheNewOne) {
    DiffPane pane(PaneSide::Left);
    pane.set_syntax_file("main.cpp");
    fill(pane, "int main() {}\n");
    pane.set_syntax_file("CMakeLists.txt");
    EXPECT_EQ(language_of(pane), "cpp") << "the text shown keeps its language";
    pane.clear();
    fill(pane, "project(a)\n");
    EXPECT_EQ(language_of(pane), "cmake") << "clear() keeps the file for later texts";
}

TEST_F(DiffPaneSyntaxTest, TheLanguageComesOnlyOnceTheTextIsIn) {
    DiffPane pane(PaneSide::Left);
    pane.set_syntax_file("main.cpp");
    const DiffReport report = report_of("int a = 1;\nint b = 2;\n", "int a = 1;\nint b = 2;\n");
    bool done = false;
    pane.show(report.left_text, report.layout, [&done] { done = true; });
    EXPECT_EQ(language_of(pane), "") << "the pane is empty while the text waits";
    run_until(done);
    ASSERT_TRUE(done);
    EXPECT_EQ(language_of(pane), "cpp");
}

TEST_F(DiffPaneSyntaxTest, MarkerRowsKeepTheirColourOverTheSyntaxColours) {
    DiffPane pane(PaneSide::Left);
    pane.apply_look(EditorLook{});
    pane.set_syntax_file("main.cpp");
    std::string left;
    std::string right;
    for (int n = 0; n < 40; ++n) {
        left += "int value = " + std::to_string(n) + ";\n";
        right += (n == 20 ? "int other = " : "int value = ") + std::to_string(n) + ";\n";
    }
    const DiffReport report = report_of(left, right);
    ASSERT_FALSE(report.layout.folds.empty());
    bool done = false;
    pane.show(report.left_text, report.layout, [&done] { done = true; });
    run_until(done);
    ASSERT_TRUE(done);
    ASSERT_EQ(language_of(pane), "cpp");
    const std::string marker = hex(
        vermilion::ui::diff_marker_text_colour(vermilion::ui::editor_scheme(false).get(), false));
    // The marker row's text starts with a number, which C++ colours otherwise.
    const vermilion::DiffFold& fold = report.layout.folds[0];
    EXPECT_EQ(text_colour_of(pane, fold.marker), marker);
    EXPECT_NE(text_colour_of(pane, fold.end), marker);
    // A line that takes longer to read than a drawing may is plain at first, and coloured soon.
    bool coloured = false;
    for (int i = 0; i < 5000 && !coloured; ++i) {
        coloured = !text_colour_of(pane, fold.end).empty();
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(coloured ? 0 : 1000);
    }
    EXPECT_TRUE(coloured);
    // Once it is open the marker row is not seen, and what it was no longer matters.
    pane.open_fold(0);
    EXPECT_NE(text_colour_of(pane, fold.marker), marker);
}

} // namespace
