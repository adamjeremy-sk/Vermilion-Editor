// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the Editor tab's rows on a real display (the tests skip without one): their place and
// labels, what they show and store, and when they are a change.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <memory>
#include <string>
#include <vector>

#include "core/editor_settings.h"
#include "ui/settings_page_editor.h"

namespace {

using vermilion::EditorSettings;
using vermilion::ui::EditorSettingsPage;

bool g_display = false;

// Where `child` sits in `grid`: its column, its row and its width in cells.
std::vector<int> cell_of(GtkWidget* grid, GtkWidget* child) {
    int column = -1;
    int row = -1;
    int width = 0;
    int height = 0;
    gtk_grid_query_child(GTK_GRID(grid), child, &column, &row, &width, &height);
    return {column, row, width};
}

class EditingPageTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() { g_display = gtk_init_check(); }

    // The page is made here, after the display check: GTK widgets need a display. A window holds
    // its widget so that nothing is left floating.
    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        window_ = GTK_WINDOW(gtk_window_new()); // toplevel; destroyed in TearDown
        page_ = std::make_unique<EditorSettingsPage>();
        gtk_window_set_child(window_, page_->widget());
        page_->set_changed([this] { ++changes_; });
    }

    void TearDown() override {
        page_.reset();
        if (window_ != nullptr) {
            gtk_window_destroy(window_);
        }
    }

    GtkCheckButton* indent() const { return GTK_CHECK_BUTTON(page_->auto_indent_check()); }
    GtkCheckButton* brackets() const { return GTK_CHECK_BUTTON(page_->brackets_check()); }
    static bool ticked(GtkCheckButton* box) { return gtk_check_button_get_active(box) != FALSE; }
    EditorSettings stored(EditorSettings base = EditorSettings{}) const {
        page_->store(base);
        return base;
    }

    GtkWindow* window_ = nullptr;
    std::unique_ptr<EditorSettingsPage> page_;
    int changes_ = 0;
};

TEST_F(EditingPageTest, WhatBelongsTogetherStandsInOneRow) {
    GtkWidget* grid = page_->widget();
    ASSERT_TRUE(GTK_IS_GRID(grid));
    ASSERT_EQ(page_->left_cells().size(), 2u); // the indentation and the lens
    GtkWidget* with = page_->left_cells()[0];
    EXPECT_EQ(std::string(gtk_label_get_label(GTK_LABEL(with))), std::string("Indent _with:"));
    EXPECT_EQ(gtk_label_get_mnemonic_widget(GTK_LABEL(with)), page_->indent_with_dropdown());
    EXPECT_EQ(cell_of(grid, with), std::vector<int>({0, 0, 1}));
    GtkWidget* row = gtk_widget_get_parent(page_->indent_with_dropdown());
    EXPECT_EQ(cell_of(grid, row), std::vector<int>({1, 0, 1}));
    GtkWidget* width = gtk_widget_get_next_sibling(page_->indent_with_dropdown());
    ASSERT_TRUE(GTK_IS_LABEL(width));
    EXPECT_EQ(std::string(gtk_label_get_label(GTK_LABEL(width))), std::string("_Tab width:"));
    EXPECT_EQ(gtk_label_get_mnemonic_widget(GTK_LABEL(width)), page_->tab_width_dropdown());
    EXPECT_EQ(gtk_widget_get_next_sibling(width), page_->tab_width_dropdown());
    EXPECT_EQ(cell_of(grid, page_->auto_indent_check()), std::vector<int>({0, 1, 2}));
    EXPECT_EQ(cell_of(grid, page_->brackets_check()), std::vector<int>({0, 2, 2}));
    EXPECT_EQ(cell_of(grid, page_->lens_check()), std::vector<int>({0, 3, 1}));
    EXPECT_EQ(cell_of(grid, page_->lens_band_dropdown()), std::vector<int>({1, 3, 1}));
    EXPECT_EQ(cell_of(grid, page_->personal_languages_check()), std::vector<int>({0, 4, 2}));
}

TEST_F(EditingPageTest, TheTabHasNoNotes) {
    int children = 0;
    for (GtkWidget* child = gtk_widget_get_first_child(page_->widget()); child != nullptr;
         child = gtk_widget_get_next_sibling(child)) {
        ++children;
    }
    EXPECT_EQ(children, 7); // five rows, two of them in two cells
}

TEST_F(EditingPageTest, TheBoxesHaveTheirLabelsAndAccessLetters) {
    EXPECT_EQ(std::string(gtk_check_button_get_label(indent())), std::string("Auto-_indent"));
    EXPECT_TRUE(gtk_check_button_get_use_underline(indent()));
    EXPECT_EQ(std::string(gtk_check_button_get_label(brackets())),
              std::string("_Matching brackets"));
    EXPECT_TRUE(gtk_check_button_get_use_underline(brackets()));
    GtkCheckButton* lens = GTK_CHECK_BUTTON(page_->lens_check());
    EXPECT_EQ(std::string(gtk_check_button_get_label(lens)), std::string("Scope le_ns"));
    EXPECT_TRUE(gtk_check_button_get_use_underline(lens));
}

TEST_F(EditingPageTest, TheLensHasABoxOfItsOwn) {
    GtkCheckButton* lens = GTK_CHECK_BUTTON(page_->lens_check());
    page_->load(EditorSettings{});
    EXPECT_FALSE(ticked(lens));
    gtk_check_button_set_active(lens, TRUE);
    EXPECT_EQ(changes_, 1);
    EditorSettings back = stored();
    EXPECT_TRUE(back.scope_lens);
    back.scope_lens = false;
    EXPECT_TRUE(back == EditorSettings{});
    page_->load(EditorSettings{});
    EXPECT_FALSE(ticked(lens));
    EditorSettings on;
    on.scope_lens = true;
    page_->load(on);
    EXPECT_TRUE(ticked(lens));
}

TEST_F(EditingPageTest, PersonalLanguageFilesHaveABox) {
    GtkCheckButton* box = GTK_CHECK_BUTTON(page_->personal_languages_check());
    EXPECT_EQ(std::string(gtk_check_button_get_label(box)),
              std::string("Personal language _files"));
    page_->load(vermilion::default_settings());
    EXPECT_FALSE(ticked(box));
    changes_ = 0;
    gtk_check_button_set_active(box, TRUE);
    EXPECT_EQ(changes_, 1);
    const EditorSettings settings = stored();
    EXPECT_TRUE(settings.personal_languages);
    page_->load(vermilion::default_settings());
    EXPECT_FALSE(ticked(box));
    page_->load(settings);
    EXPECT_TRUE(ticked(box));
}

TEST_F(EditingPageTest, TheStrengthOfTheLensIsChosenWhileItIsOn) {
    GtkDropDown* band = GTK_DROP_DOWN(page_->lens_band_dropdown());
    page_->load(EditorSettings{});
    EXPECT_EQ(gtk_drop_down_get_selected(band), 0U);
    EXPECT_FALSE(gtk_widget_get_sensitive(GTK_WIDGET(band)));
    gtk_check_button_set_active(GTK_CHECK_BUTTON(page_->lens_check()), TRUE);
    EXPECT_TRUE(gtk_widget_get_sensitive(GTK_WIDGET(band)));
    gtk_drop_down_set_selected(band, 2);
    EXPECT_EQ(changes_, 2);
    EXPECT_EQ(stored().scope_lens_band, vermilion::LensBand::Strong);
    EditorSettings medium;
    medium.scope_lens_band = vermilion::LensBand::Medium;
    page_->load(medium);
    EXPECT_EQ(gtk_drop_down_get_selected(band), 1U);
    EXPECT_TRUE(stored() == medium);
}

TEST_F(EditingPageTest, WhatToIndentWithIsStoredAndLoaded) {
    GtkDropDown* with = GTK_DROP_DOWN(page_->indent_with_dropdown());
    page_->load(vermilion::default_settings());
    EXPECT_EQ(gtk_drop_down_get_selected(with), 0u);
    changes_ = 0;
    gtk_drop_down_set_selected(with, 1);
    EXPECT_EQ(changes_, 1);
    const EditorSettings tabs = stored();
    EXPECT_EQ(tabs.indent_with, vermilion::IndentStyle::Tabs);
    page_->load(vermilion::default_settings());
    EXPECT_EQ(gtk_drop_down_get_selected(with), 0u);
    page_->load(tabs);
    EXPECT_EQ(gtk_drop_down_get_selected(with), 1u);
}

TEST_F(EditingPageTest, TheDefaultsTickAutoIndentOnly) {
    page_->load(vermilion::default_settings());
    EXPECT_TRUE(ticked(indent()));
    EXPECT_FALSE(ticked(brackets()));
}

TEST_F(EditingPageTest, LoadShowsBothSettings) {
    EditorSettings settings;
    settings.auto_indent = false;
    settings.highlight_matching_brackets = true;
    page_->load(settings);
    EXPECT_FALSE(ticked(indent()));
    EXPECT_TRUE(ticked(brackets()));
    page_->load(EditorSettings{});
    EXPECT_TRUE(ticked(indent()));
    EXPECT_FALSE(ticked(brackets()));
}

TEST_F(EditingPageTest, EachBoxIsStoredInItsOwnField) {
    page_->load(EditorSettings{});
    gtk_check_button_set_active(indent(), FALSE);
    EditorSettings back = stored();
    EXPECT_FALSE(back.auto_indent);
    EXPECT_FALSE(back.highlight_matching_brackets);
    gtk_check_button_set_active(indent(), TRUE);
    gtk_check_button_set_active(brackets(), TRUE);
    back = stored();
    EXPECT_TRUE(back.auto_indent);
    EXPECT_TRUE(back.highlight_matching_brackets);
}

TEST_F(EditingPageTest, StoreLeavesTheOtherFieldsAlone) {
    EditorSettings base;
    base.highlight_current_line = false;
    base.font = "Foo 9";
    base.tab_width = 8;
    base.confirm_large_reload = false;
    base.long_line_limit = 20000;
    page_->load(base);
    gtk_check_button_set_active(indent(), FALSE);
    gtk_check_button_set_active(brackets(), TRUE);
    EditorSettings back = stored(base);
    EXPECT_FALSE(back.auto_indent);
    EXPECT_TRUE(back.highlight_matching_brackets);
    back.auto_indent = base.auto_indent;
    back.highlight_matching_brackets = base.highlight_matching_brackets;
    EXPECT_TRUE(back == base);
}

TEST_F(EditingPageTest, LoadingIsNotAChange) {
    EditorSettings settings;
    settings.auto_indent = false;
    settings.highlight_matching_brackets = true;
    page_->load(settings);
    page_->load(EditorSettings{});
    EXPECT_EQ(changes_, 0);
}

TEST_F(EditingPageTest, TickingEitherBoxTellsTheWindow) {
    page_->load(EditorSettings{});
    gtk_check_button_set_active(indent(), FALSE);
    EXPECT_EQ(changes_, 1);
    gtk_check_button_set_active(brackets(), TRUE);
    EXPECT_EQ(changes_, 2);
}

} // namespace
