// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the Files tab's start choice on a real display (the tests skip without one): the
// drop-down "When Vermilion starts", what it shows and stores, and when it is a change.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <memory>
#include <string>

#include "core/editor_settings.h"
#include "core/start_choice.h"
#include "ui/settings_page_files.h"

namespace {

using vermilion::EditorSettings;
using vermilion::StartChoice;
using vermilion::ui::FilesSettingsPage;

bool g_display = false;

class FilesPageStartTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() { g_display = gtk_init_check(); }

    // The page is made here, after the display check: GTK widgets need a display. A window holds
    // its widget so that nothing is left floating.
    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        window_ = GTK_WINDOW(gtk_window_new()); // toplevel; destroyed in TearDown
        page_ = std::make_unique<FilesSettingsPage>();
        gtk_window_set_child(window_, page_->widget());
        page_->set_changed([this] { ++changes_; });
    }

    void TearDown() override {
        page_.reset();
        if (window_ != nullptr) {
            gtk_window_destroy(window_);
        }
    }

    GtkDropDown* dropdown() const { return GTK_DROP_DOWN(page_->start_dropdown()); }
    StartChoice stored() const {
        EditorSettings copy;
        page_->store(copy);
        return copy.start_choice;
    }

    GtkWindow* window_ = nullptr;
    std::unique_ptr<FilesSettingsPage> page_;
    int changes_ = 0;
};

TEST_F(FilesPageStartTest, TheDropDownIsOnThePageWithItsLabel) {
    ASSERT_NE(page_->start_dropdown(), nullptr);
    EXPECT_TRUE(gtk_widget_is_ancestor(page_->start_dropdown(), page_->widget()));
    GList* labels = gtk_widget_list_mnemonic_labels(page_->start_dropdown()); // ours to free
    ASSERT_EQ(g_list_length(labels), 1u);
    EXPECT_EQ(std::string(gtk_label_get_label(GTK_LABEL(labels->data))),
              std::string("_When Vermilion starts:"));
    g_list_free(labels);
}

TEST_F(FilesPageStartTest, TheDropDownOffersTheTwoChoicesInOrder) {
    GListModel* model = gtk_drop_down_get_model(dropdown()); // borrowed
    ASSERT_TRUE(GTK_IS_STRING_LIST(model));
    ASSERT_EQ(g_list_model_get_n_items(model), 2u);
    EXPECT_EQ(std::string(gtk_string_list_get_string(GTK_STRING_LIST(model), 0)),
              std::string("Open a blank page"));
    EXPECT_EQ(std::string(gtk_string_list_get_string(GTK_STRING_LIST(model), 1)),
              std::string("Reopen the tabs from last time"));
}

TEST_F(FilesPageStartTest, EachChoiceHasItsPlace) {
    EXPECT_EQ(FilesSettingsPage::start_choice_index(StartChoice::BlankPage), 0u);
    EXPECT_EQ(FilesSettingsPage::start_choice_index(StartChoice::ReopenTabs), 1u);
    EXPECT_EQ(FilesSettingsPage::start_choice_at(0), StartChoice::BlankPage);
    EXPECT_EQ(FilesSettingsPage::start_choice_at(1), StartChoice::ReopenTabs);
    EXPECT_EQ(FilesSettingsPage::start_choice_at(2), StartChoice::BlankPage);
    EXPECT_EQ(FilesSettingsPage::start_choice_at(GTK_INVALID_LIST_POSITION),
              StartChoice::BlankPage);
}

TEST_F(FilesPageStartTest, LoadShowsTheChoiceAndStoreGivesItBack) {
    EditorSettings settings;
    settings.start_choice = StartChoice::ReopenTabs;
    page_->load(settings);
    EXPECT_EQ(gtk_drop_down_get_selected(dropdown()), 1u);
    EXPECT_EQ(stored(), StartChoice::ReopenTabs);
    page_->load(vermilion::default_settings());
    EXPECT_EQ(gtk_drop_down_get_selected(dropdown()), 0u);
    EXPECT_EQ(stored(), StartChoice::BlankPage);
    EXPECT_EQ(changes_, 0);
}

TEST_F(FilesPageStartTest, ChoosingIsAChangeAndIsStored) {
    page_->load(EditorSettings{});
    gtk_drop_down_set_selected(dropdown(), 1);
    EXPECT_GE(changes_, 1);
    EXPECT_EQ(stored(), StartChoice::ReopenTabs);
}

TEST_F(FilesPageStartTest, StoreLeavesTheOtherFieldsAlone) {
    EditorSettings base;
    base.confirm_large_reload = false;
    base.long_line_limit = 20000;
    base.start_maximized = true;
    base.window_width = 900;
    page_->load(base);
    gtk_drop_down_set_selected(dropdown(), 1);
    EditorSettings back = base;
    page_->store(back);
    EXPECT_EQ(back.start_choice, StartChoice::ReopenTabs);
    back.start_choice = base.start_choice;
    EXPECT_TRUE(back == base);
}

} // namespace
