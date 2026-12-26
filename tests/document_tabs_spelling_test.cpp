// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the document tabs with a spell checker on a real display (they skip without one): every
// page gets an adapter on its own view, and a locked page is checked once it is unlocked.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>
#include <gtksourceview/gtksource.h>

#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include "core/document_list.h"
#include "diff_pixels.h"
#include "spell_test_util.h"
#include "test_environment.h"
#include "test_resource.h"
#include "ui/document_tabs.h"
#include "ui/editor_text_view.h"
#include "ui/spell_checker.h"

namespace {

namespace fs = std::filesystem;
using vermilion::DocumentId;
using vermilion::DocumentList;
using vermilion::ui::DocumentTabs;
using vermilion::ui::SpellAdapter;
using vermilion::ui::SpellChecker;

bool g_display = false;

class TabsSpellingTest : public ::testing::Test {
protected:
    // The cache folder and Enchant's are the process's own, named before GTK starts.
    static void SetUpTestSuite() {
        test_environment::cache_folder();
        spell_test::name_test_enchant();
        g_display = gtk_init_check();
        if (g_display) {
            gtk_source_init();
            test_resource::register_once();
        }
    }

    static void TearDownTestSuite() { test_environment::remove_cache_folder(); }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        g_autofree char* made = g_dir_make_tmp("vermilion-tabs-spell-XXXXXX", nullptr);
        root_ = made;
        spell_test::fill_test_enchant(spell_test::g_enchant);
        checker_ =
            std::make_unique<SpellChecker>(root_ + "/words.txt", std::vector<std::string>{"en_US"});
        vermilion::ui::SpellOptions options;
        options.check = true;
        checker_->set_options(options);
        tabs_ = std::make_unique<DocumentTabs>(
            list_, DocumentTabs::Callbacks{
                       [] {}, [](DocumentId) {}, [](const std::string&) {},
                       [](const std::string&, const std::string&) {},
                       [](DocumentId, vermilion::ui::DocumentSaver::Outcome, const std::string&) {},
                       [](DocumentId) {}, [](DocumentId) {}});
        window_ = gtk_window_new();
        gtk_window_set_child(GTK_WINDOW(window_), tabs_->widget());
        gtk_window_present(GTK_WINDOW(window_));
    }

    void TearDown() override {
        if (window_ != nullptr) {
            gtk_window_set_child(GTK_WINDOW(window_), nullptr);
            gtk_window_destroy(GTK_WINDOW(window_));
        }
        tabs_.reset();
        checker_.reset();
        std::error_code ec;
        fs::remove_all(root_, ec);
    }

    // An untitled page holding `text`; its id.
    DocumentId page_with(const char* text) {
        tabs_->add_untitled();
        const DocumentId id = *list_.active();
        gtk_text_buffer_set_text(GTK_TEXT_BUFFER(tabs_->editor(id)->buffer()), text, -1);
        return id;
    }

    // Whether the page's buffer has a marked word.
    bool marked(DocumentId id) const {
        SpellAdapter* spelling = tabs_->spelling(id);
        GtkTextIter at;
        gtk_text_buffer_get_start_iter(GTK_TEXT_BUFFER(tabs_->editor(id)->buffer()), &at);
        return gtk_text_iter_forward_to_tag_toggle(&at, spelling->misspelt_tag());
    }

    std::string root_;
    DocumentList list_;
    std::unique_ptr<SpellChecker> checker_;
    std::unique_ptr<DocumentTabs> tabs_;
    GtkWidget* window_ = nullptr; // owned by GTK; destroyed by TearDown()
};

TEST_F(TabsSpellingTest, EveryPageGetsAnAdapterWhileTheTabsHaveAChecker) {
    const DocumentId before = page_with("Hello wrold\n");
    EXPECT_EQ(tabs_->spelling(before), nullptr);
    EXPECT_EQ(tabs_->active_spelling(), nullptr);
    tabs_->set_spell_checker(checker_.get());
    ASSERT_NE(tabs_->spelling(before), nullptr);
    const DocumentId after = page_with("Another wrold\n");
    ASSERT_NE(tabs_->spelling(after), nullptr);
    EXPECT_EQ(tabs_->active_spelling(), tabs_->spelling(after));
    EXPECT_NE(tabs_->spelling(before), tabs_->spelling(after));
    EXPECT_TRUE(diff_pixels::spin_until([&] { return marked(before) && marked(after); }));
    tabs_->set_spell_checker(nullptr);
    EXPECT_EQ(tabs_->spelling(before), nullptr);
    EXPECT_EQ(tabs_->spelling(after), nullptr);
}

TEST_F(TabsSpellingTest, TheAdapterDotsThePagesOwnView) {
    tabs_->set_spell_checker(checker_.get());
    const DocumentId id = page_with("Hello wrold\n");
    GtkWidget* view = tabs_->editor(id)->view();
    ASSERT_TRUE(vermilion::ui::is_editor_text_view(view));
    EXPECT_TRUE(diff_pixels::spin_until([&] { return marked(id); }));
}

TEST_F(TabsSpellingTest, ALockedPageIsCheckedOnceItIsUnlocked) {
    tabs_->set_spell_checker(checker_.get());
    tabs_->add_untitled();
    const DocumentId id = *list_.active();
    tabs_->editor(id)->set_locked(true);
    gtk_text_buffer_set_text(GTK_TEXT_BUFFER(tabs_->editor(id)->buffer()), "Hello wrold\n", -1);
    diff_pixels::spin(800);
    EXPECT_FALSE(marked(id));
    tabs_->editor(id)->set_locked(false);
    EXPECT_TRUE(diff_pixels::spin_until([&] { return marked(id); }));
}

} // namespace
