// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Helpers of the spell checking display tests: Enchant's folder, the cache folder, a window with an
// editor text view, a checker, and the words a buffer has marked.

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
#include "ui/editor_text_view.h"
#include "ui/languages.h"
#include "ui/spell_view_of_page.h"
#include "ui/text_colours.h"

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
        buffer_ = gtk_text_buffer_new(nullptr);
        if (id != nullptr) {
            vermilion::ui::TextColours::of(buffer_).set_language(
                vermilion::ui::languages().find(id));
        }
        gtk_text_buffer_set_text(GTK_TEXT_BUFFER(buffer_), text.c_str(),
                                 static_cast<int>(text.size()));
        view_ = vermilion::ui::editor_text_view_new(buffer_);
        g_object_unref(buffer_); // the view holds it
        gtk_text_view_set_monospace(GTK_TEXT_VIEW(view_), TRUE);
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

    GtkTextBuffer* text() const { return GTK_TEXT_BUFFER(buffer_); }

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
        adapter_ = vermilion::ui::spelling_of(view_, *checker_, [this] { return busy_; });
    }

    // Replaces the characters [from, to) with `with`, as one edit after the other.
    void replace(int from, int to, const char* with) {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_iter_at_offset(text(), &start, from);
        gtk_text_buffer_get_iter_at_offset(text(), &end, to);
        gtk_text_buffer_delete(text(), &start, &end);
        gtk_text_buffer_get_iter_at_offset(text(), &start, from);
        gtk_text_buffer_insert(text(), &start, with, -1);
    }

    std::string root_;
    std::unique_ptr<vermilion::SpellChecker> checker_;
    GtkWidget* window_ = nullptr;     // owned by GTK; destroyed by TearDown()
    GtkTextBuffer* buffer_ = nullptr; // owned by the view
    GtkWidget* view_ = nullptr;       // owned by the window
    bool busy_ = false;
    std::unique_ptr<vermilion::SpellAdapter> adapter_;
};

} // namespace spell_test
