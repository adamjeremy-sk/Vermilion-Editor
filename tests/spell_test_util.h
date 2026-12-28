// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Helpers of the spell checking display tests: Enchant's folder, the cache folder, a window with a
// view of our own text, a checker, and the words a buffer has marked.

#pragma once

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "diff_pixels.h"
#include "flow/spell_adapter.h"
#include "flow/spell_checker.h"
#include "spell_test_enchant.h"
#include "test_environment.h"
#include "text/own_text.h"
#include "ui/editor_scheme.h"
#include "ui/languages.h"
#include "ui/own_view.h"
#include "ui/page_looks.h"
#include "ui/spell_view_of_page.h"
#include "ui/view_cursor.h"

namespace spell_test {

inline bool g_display = false;
inline std::string g_enchant; // Enchant's folder, named to it once, before GTK starts

// Names Enchant's folder to it, once for the process and before GTK starts.
inline void name_test_enchant() {
    if (g_enchant.empty()) {
        g_enchant = test_environment::cache_folder() + "/enchant";
        test_environment::set_before_gtk("ENCHANT_CONFIG_DIR", g_enchant);
        test_environment::set_before_gtk("ASPELL_CONF", "home-dir " + g_enchant);
    }
}

// The process has a cache folder of its own (test_environment.h) with Enchant's folder in it, which
// each test finds as spell_test_enchant.h fills it; Vermilion's list is in a folder of the test's.
// The tests skip without a display.
class SpellDisplayTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        test_environment::cache_folder();
        name_test_enchant();
        g_display = gtk_init_check();
    }

    static void TearDownTestSuite() { test_environment::remove_cache_folder(); }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        g_autofree char* made = g_dir_make_tmp("vermilion-spell-view-XXXXXX", nullptr);
        ASSERT_NE(made, nullptr);
        root_ = made;
        fill_test_enchant(g_enchant);
        checker_ = std::make_unique<vermilion::SpellChecker>(
            root_ + "/vermilion/words.txt",
            std::vector<std::string>{"en_US.UTF-8", "en_US", "en", "C"});
        vermilion::SpellOptions options;
        options.check = true;
        checker_->set_options(options);
    }

    void TearDown() override {
        adapter_.reset();
        looks_.reset();
        if (window_ != nullptr) {
            gtk_window_destroy(GTK_WINDOW(window_));
        }
        checker_.reset();
        std::error_code ec;
        std::filesystem::remove_all(root_, ec);
    }

    // A window `width` by `height` with an editor text view showing `text` in the language `id`
    // (nullptr: plain text), drawn; then, with `checked`, the adapter.
    void show(const std::string& text, const char* id, int width = 600, int height = 400,
              bool checked = true) {
        window_ = gtk_window_new();
        gtk_window_set_default_size(GTK_WINDOW(window_), width, height);
        document_ = std::make_shared<vermilion::OwnText>();
        document_->load(text);
        view_ = vermilion::ui::own_view_new(document_);
        looks_ = std::make_unique<vermilion::ui::PageLooks>(view_, *document_);
        looks_->set_scheme(vermilion::ui::editor_scheme(false));
        set_language(id);
        vermilion::ui::own_view_set_wrap(view_, false);
        vermilion::ui::own_view_cursor(view_).set_on(true);
        vermilion::ui::own_view_set_editable(view_, true);
        gtk_widget_add_css_class(view_, "monospace");
        GtkWidget* scrolled = gtk_scrolled_window_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), view_);
        gtk_window_set_child(GTK_WINDOW(window_), scrolled);
        gtk_window_present(GTK_WINDOW(window_));
        diff_pixels::wait_drawn(view_);
        if (checked) {
            attach();
        }
    }

    // Runs the main loop until the adapter has nothing left to do (at most ten seconds).
    bool settle() {
        return diff_pixels::spin_until([this] { return adapter_->settled(); });
    }

    vermilion::OwnText& text() const { return *document_; }

    // Null: plain text.
    void set_language(const char* id) const {
        looks_->colours().set_language(id != nullptr ? vermilion::ui::languages().find(id)
                                                     : nullptr);
    }

    // The marked words, in their order.
    std::vector<std::string> marked() const {
        std::vector<std::string> words;
        const vermilion::TextRanges& misspelt = adapter_->misspelt();
        for (auto word = misspelt.ending_after(0); word.has_value();
             word = misspelt.ending_after(word->to)) {
            words.push_back(adapter_->text()->piece(word->from, word->to));
        }
        return words;
    }

    // Checks the text shown.
    void attach() {
        adapter_ = vermilion::ui::spelling_of(view_, document_, *looks_, *checker_,
                                              [this] { return busy_; });
    }

    // Replaces the characters [from, to) with `with`, as one edit after the other.
    void replace(int from, int to, const char* with) {
        text().replace(from, to, "");
        text().replace(from, from, with);
    }

    std::string root_;
    std::unique_ptr<vermilion::SpellChecker> checker_;
    GtkWidget* window_ = nullptr; // owned by GTK; destroyed by TearDown()
    std::shared_ptr<vermilion::OwnText> document_;
    GtkWidget* view_ = nullptr; // owned by the window
    bool busy_ = false;
    std::unique_ptr<vermilion::ui::PageLooks> looks_;
    std::unique_ptr<vermilion::SpellAdapter> adapter_;
};

} // namespace spell_test
