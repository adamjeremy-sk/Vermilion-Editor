// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the look of the editor pages on a real display: EditorPage::apply_look, and
// DocumentTabs::set_look giving it to the pages that are open and the ones made later.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <filesystem>
#include <memory>
#include <string>
#include <system_error>

#include "core/document_list.h"
#include "core/editor_look.h"
#include "own_text_util.h"
#include "test_resource.h"
#include "ui/document_tabs.h"
#include "ui/editor_page.h"
#include "ui/font_css.h"
#include "ui/own_view.h"
#include "ui/row_scroll.h"
#include "ui/view_typing.h"

namespace {

namespace fs = std::filesystem;
using vermilion::DocumentList;
using vermilion::EditorLook;
using vermilion::OwnText;
using vermilion::test::set_all;
using vermilion::ui::DocumentTabs;
using vermilion::ui::EditorPage;
using vermilion::ui::kEditorFontClass;

constexpr char kLightScheme[] = "vermilion-classic";
constexpr char kDarkScheme[] = "vermilion-classic-dark";

bool g_display = false;

// The test's own cache folder: XDG_CACHE_HOME points here before GLib is asked for the cache
// folder, so the tests never write into the real cache of the person who runs them.
std::string& cache_root() {
    static std::string root;
    return root;
}

// Every test needs GTK on a real display; without one (a build server) they are skipped.
class LookTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        gchar* made = g_dir_make_tmp("vermilion-look-XXXXXX", nullptr);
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

    static EditorPage::Callbacks quiet_callbacks() {
        return EditorPage::Callbacks{
            [] {},       [](int) {},
            [](bool) {}, [] {},
            [](int) {},  [](vermilion::ui::LoadOutcome) {},
            [] {},       [](vermilion::DocumentSaver::Outcome, const std::string&) {},
            [] {}};
    }

    static DocumentTabs::Callbacks tabs_callbacks(int* changes) {
        return DocumentTabs::Callbacks{
            [changes] { ++*changes; },
            [](vermilion::DocumentId) {},
            [](const std::string&) {},
            [](const std::string&, const std::string&) {},
            [](vermilion::DocumentId, vermilion::DocumentSaver::Outcome, const std::string&) {},
            [](vermilion::DocumentId) {},
            [](vermilion::DocumentId) {}};
    }

    static std::string scheme_id(const EditorPage& page) {
        const vermilion::StyleScheme* scheme = page.looks().scheme();
        return scheme != nullptr ? scheme->id() : "";
    }

    static vermilion::ui::ViewTyping& typing(const EditorPage& page) {
        return vermilion::ui::own_view_typing(page.view());
    }
    static int tab_width(const EditorPage& page) {
        return vermilion::ui::own_view_tab_width(page.view());
    }
    // What is behind the number of the cursor's line tells whether that is marked.
    static bool current_line(const EditorPage& page) {
        return page.looks().number_band() != nullptr;
    }

    static EditorLook dark_look() {
        EditorLook look;
        look.dark = true;
        look.highlight_current_line = false;
        look.tab_width = 8;
        look.auto_indent = false;
        look.highlight_matching_brackets = true;
        return look;
    }
};

TEST_F(LookTest, ANewPageHasTheDefaultLook) {
    EditorPage page(quiet_callbacks());
    EXPECT_EQ(scheme_id(page), std::string(kLightScheme));
    EXPECT_TRUE(current_line(page));
    EXPECT_EQ(tab_width(page), 4);
    EXPECT_TRUE(typing(page).types_spaces());
    EXPECT_TRUE(gtk_widget_has_css_class(page.view(), kEditorFontClass));
}

// The manual says so and the menu shows it. For some hours every document of our own view was
// wrapped, and no test had asked.
TEST_F(LookTest, ADocumentOpensWithoutWordWrap) {
    EditorPage page(quiet_callbacks());
    EXPECT_FALSE(page.wraps());
    page.set_wrap(true);
    EXPECT_TRUE(page.wraps());
    EditorPage other(quiet_callbacks());
    EXPECT_FALSE(other.wraps());
}

TEST_F(LookTest, TypewriterModeIsTheLooksToTurnOn) {
    EditorPage page(quiet_callbacks());
    GtkWindow* window = GTK_WINDOW(gtk_window_new()); // toplevel; destroyed below
    gtk_window_set_default_size(window, 500, 400);
    gtk_window_set_child(window, page.widget());
    gtk_window_present(window);
    EditorLook look;
    look.typewriter_mode = true;
    page.apply_look(look);
    EXPECT_TRUE(page.view_position().centred);
    page.apply_look(EditorLook{});
    EXPECT_FALSE(page.view_position().centred);
    gtk_window_set_child(window, nullptr);
    gtk_window_destroy(window);
}

// A reload puts the cursor back where it was, which is no move of the person's: who had scrolled
// away from the cursor stays there, and otherwise the line is in the middle again.
TEST_F(LookTest, AReloadKeepsThePlaceInTypewriterMode) {
    EditorPage page(quiet_callbacks());
    GtkWindow* window = GTK_WINDOW(gtk_window_new()); // toplevel; destroyed below
    gtk_window_set_default_size(window, 500, 400);
    gtk_window_set_child(window, page.widget());
    EditorLook look;
    look.typewriter_mode = true;
    page.apply_look(look);
    OwnText& document = *page.document();
    std::string text;
    for (int i = 0; i < 300; ++i) {
        text += "a line\n";
    }
    set_all(document, text);
    gtk_window_present(window);
    GtkAdjustment* scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(page.view()));
    const auto settle = [scroll] { // until nothing has moved for a while, on a busy computer too
        double value = -1;
        for (int still = 0; still < 300; ++still) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(1000);
            if (gtk_adjustment_get_value(scroll) != value) {
                value = gtk_adjustment_get_value(scroll);
                still = 0;
            }
        }
    };
    const auto put_back = [&](const vermilion::ui::ViewPosition& place) {
        set_all(document, ("one more\n" + text));
        page.restore_view_position(place);
        settle();
    };
    settle();
    int line = document.line_start(150);
    document.select({line, line});
    settle();
    const double middle = gtk_adjustment_get_value(scroll);
    ASSERT_GT(middle, 500.0);
    EXPECT_TRUE(page.view_position().centred);
    put_back(page.view_position());
    EXPECT_NEAR(gtk_adjustment_get_value(scroll), middle, 1.0);
    EXPECT_TRUE(page.view_position().centred);

    vermilion::ui::ViewPosition away = page.view_position();
    away.centred = false; // as after a turn of the wheel
    away.top_line = 8;
    away.top_offset = 0;
    put_back(away);
    EXPECT_EQ(vermilion::ui::own_view_scroll(page.view()).top().line, 8);
    EXPECT_FALSE(page.view_position().centred);
    gtk_window_set_child(window, nullptr);
    gtk_window_destroy(window);
}

TEST_F(LookTest, TheDarkLookChangesTheSchemeTheLineAndTheTab) {
    EditorPage page(quiet_callbacks());
    page.apply_look(dark_look());
    EXPECT_EQ(scheme_id(page), std::string(kDarkScheme));
    EXPECT_FALSE(current_line(page));
    EXPECT_EQ(tab_width(page), 8);
    EXPECT_TRUE(typing(page).types_spaces());
}

TEST_F(LookTest, TheLightLookComesBack) {
    EditorPage page(quiet_callbacks());
    page.apply_look(dark_look());
    page.apply_look(EditorLook{});
    EXPECT_EQ(scheme_id(page), std::string(kLightScheme));
    EXPECT_TRUE(current_line(page));
    EXPECT_EQ(tab_width(page), 4);
}

TEST_F(LookTest, TheMisspeltWordsDotsFollowTheScheme) {
    EditorPage page(quiet_callbacks());
    const auto colour = [&page] {
        g_autofree char* text = gdk_rgba_to_string(&page.looks().misspelt_colour());
        return std::string(text);
    };
    const auto named = [](const char* hex) {
        GdkRGBA rgba{};
        gdk_rgba_parse(&rgba, hex);
        g_autofree char* text = gdk_rgba_to_string(&rgba);
        return std::string(text);
    };
    EXPECT_EQ(colour(), named(vermilion::ui::kMisspeltLight));
    page.apply_look(dark_look());
    EXPECT_EQ(colour(), named(vermilion::ui::kMisspeltDark));
    page.apply_look(EditorLook{});
    EXPECT_EQ(colour(), named(vermilion::ui::kMisspeltLight));
}

TEST_F(LookTest, TheClassIsOnTheTextViewOnceAndOnlyThere) {
    EditorPage page(quiet_callbacks());
    page.apply_look(dark_look());
    page.apply_look(dark_look());
    EXPECT_TRUE(gtk_widget_has_css_class(page.view(), kEditorFontClass));
    EXPECT_FALSE(gtk_widget_has_css_class(page.widget(), kEditorFontClass));
}

TEST_F(LookTest, TheTextTheCursorAndTheModifiedFlagStay) {
    EditorPage page(quiet_callbacks());
    OwnText& document = *page.document();
    document.load("one\ntwo\nthree");
    const bool modified = page.modified();
    int place = 6;
    document.select({place, place});
    page.apply_look(dark_look());
    EXPECT_EQ(page.text(), std::string("one\ntwo\nthree"));
    EXPECT_EQ(page.modified(), modified);
    place = document.selection().cursor;
    EXPECT_EQ(place, 6);
}

TEST_F(LookTest, TheTabsHaveTheDefaultLookAtFirst) {
    DocumentList list;
    int changes = 0;
    DocumentTabs tabs(list, tabs_callbacks(&changes));
    EXPECT_TRUE(tabs.look() == EditorLook{});
    tabs.add_untitled();
    ASSERT_NE(tabs.active_editor(), nullptr);
    EXPECT_EQ(scheme_id(*tabs.active_editor()), std::string(kLightScheme));
}

TEST_F(LookTest, SetLookReachesTheOpenPages) {
    DocumentList list;
    int changes = 0;
    DocumentTabs tabs(list, tabs_callbacks(&changes));
    tabs.add_untitled();
    tabs.add_untitled();
    tabs.set_look(dark_look());
    EXPECT_TRUE(tabs.look() == dark_look());
    ASSERT_EQ(list.records().size(), std::size_t{2});
    for (const vermilion::DocumentRecord& record : list.records()) {
        EditorPage* page = tabs.editor(record.id); // borrowed
        ASSERT_NE(page, nullptr);
        EXPECT_EQ(scheme_id(*page), std::string(kDarkScheme));
        EXPECT_EQ(tab_width(*page), 8);
        EXPECT_FALSE(current_line(*page));
    }
}

TEST_F(LookTest, APageMadeLaterHasTheLookToo) {
    DocumentList list;
    int changes = 0;
    DocumentTabs tabs(list, tabs_callbacks(&changes));
    tabs.set_look(dark_look());
    tabs.add_untitled();
    ASSERT_NE(tabs.active_editor(), nullptr);
    EXPECT_EQ(scheme_id(*tabs.active_editor()), std::string(kDarkScheme));
    EXPECT_EQ(tab_width(*tabs.active_editor()), 8);
}

TEST_F(LookTest, SetLookTellsTheWindow) {
    DocumentList list;
    int changes = 0;
    DocumentTabs tabs(list, tabs_callbacks(&changes));
    tabs.add_untitled();
    changes = 0;
    tabs.set_look(dark_look());
    EXPECT_EQ(changes, 1);
}

TEST_F(LookTest, ANewPageIndentsAndLeavesBracketsUnshaded) {
    EditorPage page(quiet_callbacks());
    EXPECT_TRUE(typing(page).auto_indent());
    EXPECT_FALSE(page.looks().brackets());
}

TEST_F(LookTest, TheLookSwitchesIndentAndBracketsBothWays) {
    EditorPage page(quiet_callbacks());
    page.apply_look(dark_look());
    EXPECT_FALSE(typing(page).auto_indent());
    EXPECT_TRUE(page.looks().brackets());
    page.apply_look(EditorLook{});
    EXPECT_TRUE(typing(page).auto_indent());
    EXPECT_FALSE(page.looks().brackets());
}

TEST_F(LookTest, EachEditingSwitchActsAlone) {
    EditorPage page(quiet_callbacks());
    EditorLook look;
    look.auto_indent = false;
    page.apply_look(look);
    EXPECT_FALSE(typing(page).auto_indent());
    EXPECT_FALSE(page.looks().brackets());
    look = EditorLook{};
    look.highlight_matching_brackets = true;
    page.apply_look(look);
    EXPECT_TRUE(typing(page).auto_indent());
    EXPECT_TRUE(page.looks().brackets());
}

TEST_F(LookTest, SetLookGivesTheEditingSwitchesToEveryPage) {
    DocumentList list;
    int changes = 0;
    DocumentTabs tabs(list, tabs_callbacks(&changes));
    tabs.add_untitled();
    tabs.add_untitled();
    tabs.set_look(dark_look());
    tabs.add_untitled();
    ASSERT_EQ(list.records().size(), std::size_t{3});
    for (const vermilion::DocumentRecord& record : list.records()) {
        EditorPage* page = tabs.editor(record.id); // borrowed
        ASSERT_NE(page, nullptr);
        EXPECT_FALSE(typing(*page).auto_indent());
        EXPECT_TRUE(page->looks().brackets());
    }
}

TEST_F(LookTest, SetLookWithoutPagesIsFine) {
    DocumentList list;
    int changes = 0;
    DocumentTabs tabs(list, tabs_callbacks(&changes));
    tabs.set_look(dark_look());
    EXPECT_TRUE(tabs.look() == dark_look());
}

} // namespace
