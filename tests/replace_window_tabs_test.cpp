// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the Replace window's scope "All open tabs" on a real display (they skip without one):
// the question which tabs, its answers, and what the buttons are meanwhile.

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "diff_pixels.h"
#include "flow/glib_timer.h"
#include "gtkx/object_ptr.h"
#include "own_text_util.h"
#include "ui/reader_name.h"
#include "ui/replace_window.h"

namespace {

using vermilion::DocumentId;
using vermilion::GlibTimer;
using vermilion::ReplaceInTabs;
using Buffer = std::shared_ptr<vermilion::OwnText>;

// The first widget in `widget`, itself among them, that `wanted` says yes to.
GtkWidget* find_widget(GtkWidget* widget, const std::function<bool(GtkWidget*)>& wanted) {
    if (wanted(widget)) {
        return widget;
    }
    for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
         child = gtk_widget_get_next_sibling(child)) {
        if (GtkWidget* found = find_widget(child, wanted)) {
            return found;
        }
    }
    return nullptr;
}

GtkWidget* button(GtkWindow* window, const std::string& label) {
    return find_widget(GTK_WIDGET(window), [&label](GtkWidget* widget) {
        if (GTK_IS_BUTTON(widget)) {
            const char* text = gtk_button_get_label(GTK_BUTTON(widget));
            return text != nullptr && label == text;
        }
        if (GTK_IS_CHECK_BUTTON(widget)) {
            const char* text = gtk_check_button_get_label(GTK_CHECK_BUTTON(widget));
            GtkWidget* child = gtk_check_button_get_child(GTK_CHECK_BUTTON(widget));
            return (text != nullptr && label == text) ||
                   (GTK_IS_LABEL(child) && label == gtk_label_get_text(GTK_LABEL(child)));
        }
        return false;
    });
}

class ReplaceWindowTabsTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!gtk_init_check()) {
            GTEST_SKIP() << "no display";
        }
        parent_ = GTK_WINDOW(gtk_window_new());
        gtk_window_present(parent_);
        vermilion::ui::ReplaceWindow::Host host;
        host.message = [this](const std::string& message) { said_ = message; };
        host.open_tabs = [this] {
            std::vector<ReplaceInTabs::Tab> tabs;
            for (const auto& [id, buffer] : buffers_) {
                const std::string number = std::to_string(id);
                tabs.push_back({id, id == 3 ? "2.txt" : number + ".txt", "/" + number + "/x.txt",
                                buffer, true});
            }
            return tabs;
        };
        host.lock_tab = [](DocumentId) { return true; };
        host.unlock_tab = [](DocumentId) {};
        window_ = std::make_unique<vermilion::ui::ReplaceWindow>(parent_, search_, replace_,
                                                                 std::move(host));
    }

    void TearDown() override {
        window_.reset();
        if (parent_ != nullptr) {
            gtk_window_destroy(parent_);
        }
    }

    void open(DocumentId id, const char* text) {
        buffers_[id] = std::make_shared<vermilion::OwnText>();
        buffers_[id]->load(text);
    }

    std::string text(DocumentId id) { return buffers_[id]->all(); }

    // Opens the window over tab 1, to replace "one" by "1" in all tabs, and presses Replace All.
    void replace_all() {
        search_.search_in(vermilion::test::searched_text(buffers_[1]));
        replace_.set_replacement("1");
        window_->open("one");
        click(window_->window(), "All open _tabs");
        click(window_->window(), "Replace _All");
    }

    void click(GtkWindow* window, const char* label) {
        GtkWidget* found = button(window, label);
        ASSERT_NE(found, nullptr) << label;
        ASSERT_TRUE(gtk_widget_get_sensitive(found)) << label;
        if (GTK_IS_CHECK_BUTTON(found)) {
            GtkCheckButton* check = GTK_CHECK_BUTTON(found);
            gtk_check_button_set_active(check, gtk_check_button_get_active(check) ? FALSE : TRUE);
        } else {
            g_signal_emit_by_name(found, "clicked");
        }
    }

    // The window that asks which tabs, once it is there.
    GtkWindow* question() {
        GtkWindow* asked = nullptr;
        diff_pixels::spin_until([&] {
            asked = nullptr;
            GListModel* all = gtk_window_get_toplevels(); // borrowed
            for (guint i = 0; i < g_list_model_get_n_items(all); ++i) {
                auto* one = static_cast<GtkWindow*>(g_list_model_get_item(all, i));
                if (gtk_window_get_transient_for(one) == window_->window()) {
                    asked = one;
                }
                g_object_unref(one);
            }
            return asked != nullptr;
        });
        return asked;
    }

    bool until_done() {
        return diff_pixels::spin_until([this] { return !window_->running(); });
    }

    vermilion::SearchController search_{std::make_unique<GlibTimer>()};
    vermilion::ReplaceController replace_{search_, std::make_unique<GlibTimer>()};
    std::map<DocumentId, Buffer> buffers_;
    GtkWindow* parent_ = nullptr;
    std::unique_ptr<vermilion::ui::ReplaceWindow> window_;
    std::string said_;
};

TEST_F(ReplaceWindowTabsTest, TheTickedTabsAreChanged) {
    open(1, "one one");
    open(2, "one");
    open(3, "one");
    replace_all();
    EXPECT_TRUE(window_->running());
    EXPECT_NE(button(window_->window(), "C_ancel"), nullptr);
    GtkWindow* asked = question();
    ASSERT_NE(asked, nullptr);
    click(asked, "1.txt");
    GtkWidget* go = button(asked, "_Replace");
    // Two tabs of one name go by their paths.
    click(asked, "/2/x.txt");
    EXPECT_TRUE(gtk_widget_get_sensitive(go));
    click(asked, "/3/x.txt");
    EXPECT_FALSE(gtk_widget_get_sensitive(go));
    click(asked, "/3/x.txt");
    click(asked, "1.txt");
    click(asked, "_Replace");
    ASSERT_TRUE(until_done());
    EXPECT_EQ(text(1), "1 1");
    EXPECT_EQ(text(2), "one");
    EXPECT_EQ(text(3), "1");
    EXPECT_EQ(said_, "Replaced 3 matches: 1.txt, 2.txt");
    EXPECT_EQ(replace_.status(), said_);
    EXPECT_NE(button(window_->window(), "Replace _All"), nullptr);
}

TEST_F(ReplaceWindowTabsTest, CancelLeavesEverythingAsItWas) {
    open(1, "one one");
    open(2, "one");
    replace_all();
    GtkWindow* asked = question();
    ASSERT_NE(asked, nullptr);
    click(asked, "C_ancel");
    EXPECT_FALSE(window_->running());
    EXPECT_EQ(text(1), "one one");
    EXPECT_EQ(said_, "Stopped, nothing was replaced");
    // The search goes on as before.
    EXPECT_TRUE(diff_pixels::spin_until([this] { return search_.session()->count() == 2; }));
}

TEST_F(ReplaceWindowTabsTest, TheQuestionGoesWithTheWork) {
    open(1, "one");
    open(2, "one");
    replace_all();
    ASSERT_NE(question(), nullptr);
    window_->cancel();
    EXPECT_FALSE(window_->running());
    GListModel* all = gtk_window_get_toplevels(); // borrowed
    EXPECT_EQ(g_list_model_get_n_items(all), 2u); // the main window and this one
}

TEST_F(ReplaceWindowTabsTest, AWrongPatternIsNoWork) {
    open(1, "one");
    open(2, "one");
    replace_all();
    window_->cancel();
    click(window_->window(), "Regular e_xpression");
    search_.set_text("(");
    click(window_->window(), "Replace _All");
    EXPECT_FALSE(window_->running());
    EXPECT_TRUE(replace_.status_is_problem());
}

TEST_F(ReplaceWindowTabsTest, TabLeadsThroughTheTextsThenTheChoicesThenTheButtons) {
    open(1, "one");
    search_.search_in(vermilion::test::searched_text(buffers_[1]));
    window_->open("one");
    GtkWindow* window = window_->window();
    const auto where = [window] { return gtk_window_get_focus(window); };
    const auto tab = [window](GtkDirectionType way) {
        EXPECT_TRUE(gtk_widget_child_focus(GTK_WIDGET(window), way));
    };
    GtkWidget* find = where();
    ASSERT_NE(find, nullptr);
    tab(GTK_DIR_TAB_FORWARD);
    gtk_editable_set_text(GTK_EDITABLE(gtk_widget_get_parent(where())), "two");
    EXPECT_EQ(replace_.replacement(), "two");
    tab(GTK_DIR_TAB_BACKWARD);
    EXPECT_EQ(where(), find);
    tab(GTK_DIR_TAB_FORWARD);
    tab(GTK_DIR_TAB_FORWARD);
    EXPECT_EQ(where(), button(window, "Match _case"));
    while (GTK_IS_CHECK_BUTTON(where())) {
        tab(GTK_DIR_TAB_FORWARD);
    }
    EXPECT_EQ(where(), button(window, "Find _Next"));
}

// GTK's own button takes one press in a quarter of a second.
TEST_F(ReplaceWindowTabsTest, EveryPressCountsHoweverQuicklyTheyCome) {
    open(1, "one one one one one one one one");
    search_.search_in(vermilion::test::searched_text(buffers_[1]));
    window_->open("one");
    const auto at = [this] { return buffers_[1]->selection().start() / 4; };
    GtkWidget* next = button(window_->window(), "Find _Next");
    GtkWidget* entry = gtk_widget_get_parent(gtk_window_get_focus(window_->window()));
    ASSERT_TRUE(GTK_IS_ENTRY(entry));
    g_signal_emit_by_name(entry, "activate");
    const int first = at();
    for (int i = 0; i < 3; ++i) {
        g_signal_emit_by_name(entry, "activate");
    }
    EXPECT_EQ(at(), first + 3);
    for (int i = 0; i < 3; ++i) {
        gtk_widget_mnemonic_activate(next, FALSE);
    }
    EXPECT_EQ(at(), first + 6);
}

// GTK 4.14 gave it the text with the underscore of the access letter.
TEST_F(ReplaceWindowTabsTest, AScreenReaderHearsTheTextOfACheckBox) {
    const auto box = vermilion::gtkx::ObjectPtr<GtkWidget>::adopt_floating(
        vermilion::ui::check_box("Match _case"));
    g_autofree char* wrong = gtk_test_accessible_check_property(
        GTK_ACCESSIBLE(box.get()), GTK_ACCESSIBLE_PROPERTY_LABEL, "Match case");
    EXPECT_EQ(wrong, nullptr) << wrong;
    EXPECT_STREQ(gtk_check_button_get_label(GTK_CHECK_BUTTON(box.get())), "Match _case");
}

} // namespace
