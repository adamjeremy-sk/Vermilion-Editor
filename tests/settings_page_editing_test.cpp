// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the Editor tab's two check boxes on a real display (the tests skip without one):
// auto-indent and bracket shading, their place and labels, what they show and store, and when
// they are a change.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <memory>
#include <string>

#include "core/editor_settings.h"
#include "ui/settings_page_editor.h"

namespace {

using vermilion::EditorSettings;
using vermilion::ui::EditorSettingsPage;

bool g_display = false;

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

TEST_F(EditingPageTest, TheBoxesComeAfterTheTabWidthInOrder) {
    GtkWidget* child = gtk_widget_get_first_child(page_->widget()); // borrowed
    ASSERT_NE(child, nullptr);
    EXPECT_TRUE(gtk_widget_is_ancestor(page_->tab_width_dropdown(), child));
    child = gtk_widget_get_next_sibling(child); // the tab width's note
    ASSERT_TRUE(GTK_IS_LABEL(child));
    child = gtk_widget_get_next_sibling(child);
    EXPECT_EQ(child, page_->auto_indent_check());
    child = gtk_widget_get_next_sibling(child);
    ASSERT_TRUE(GTK_IS_LABEL(child));
    EXPECT_EQ(std::string(gtk_label_get_label(GTK_LABEL(child))),
              std::string("Shift+Enter starts a new line without indentation."));
    child = gtk_widget_get_next_sibling(child);
    EXPECT_EQ(child, page_->brackets_check());
    EXPECT_EQ(gtk_widget_get_next_sibling(child), nullptr);
}

TEST_F(EditingPageTest, TheBoxesHaveTheirLabelsAndAccessLetters) {
    EXPECT_EQ(std::string(gtk_check_button_get_label(indent())),
              std::string("Auto-_indent new lines"));
    EXPECT_TRUE(gtk_check_button_get_use_underline(indent()));
    EXPECT_EQ(std::string(gtk_check_button_get_label(brackets())),
              std::string("Highlight _matching brackets"));
    EXPECT_TRUE(gtk_check_button_get_use_underline(brackets()));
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
