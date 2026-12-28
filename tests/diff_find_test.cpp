// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of Find in the diff window on a real display (the tests skip without one): the pane it
// searches, the search following the focus and the panes' new texts, the folds it shows, the
// search started again when the folds change, and its window; and the selection rule that the
// main window shares (no display needed).

#include "ui/diff_find.h"

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "core/diff_job.h"
#include "diff_pane_harness.h"
#include "diff_pixels.h"
#include "flow/debounce_timer.h"
#include "flow/search_controller.h"
#include "flow/search_session.h"
#include "gtkx/object_ptr.h"
#include "ui/diff_view.h"
#include "ui/find_window.h"

namespace {

using diff_pane_harness::report_of;
using diff_pane_harness::run_until;
using diff_pixels::spin_until;
using vermilion::SearchController;
using vermilion::gtkx::ObjectPtr;
using vermilion::ui::DiffFind;
using vermilion::ui::DiffView;

using vermilion::OwnText;

bool g_display = false;

// A timer that never fires: the tests apply the typed text themselves.
class NeverTimer : public vermilion::DebounceTimer {
public:
    void start(unsigned, std::function<void()>) override {}
    void stop() override {}
};

// 10 lines on each side; the right side has line 5 changed to "needle 5". "needle" stands on
// lines 1, 4 and 7 of both sides. No fold: the left pane holds 3 needles, the right pane 4.
vermilion::DiffReport needles() {
    std::string left;
    std::string right;
    for (int n = 0; n < 10; ++n) {
        const std::string number = std::to_string(n);
        const std::string line = (n == 1 || n == 4 || n == 7 ? "needle " : "row ") + number + "\n";
        left += line;
        right += n == 5 ? "needle " + number + "\n" : line;
    }
    return report_of(left, right);
}

// 60 lines on each side; the right side has line 20 changed ("new 20") and line 40 changed
// ("needle 40"). "needle" stands on lines 5, 22 and 30 of both sides: 5 lies in the first fold
// and 30 in the second, 22 stays in view next to the change at 20. So the left pane holds 3
// needles, 1 of them in view while folded; the right pane 4, 2 of them in view.
vermilion::DiffReport folded_needles() {
    std::string left;
    std::string right;
    for (int n = 0; n < 60; ++n) {
        const std::string number = std::to_string(n);
        const std::string line =
            (n == 5 || n == 22 || n == 30 ? "needle " : "row ") + number + "\n";
        left += line;
        if (n == 20) {
            right += "new " + number + "\n";
        } else if (n == 40) {
            right += "needle " + number + "\n";
        } else {
            right += line;
        }
    }
    return report_of(left, right);
}

class DiffFindTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() { g_display = gtk_init_check(); }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        window_ = GTK_WINDOW(gtk_window_new()); // toplevel; destroyed in TearDown
        gtk_window_set_default_size(window_, 600, 400);
        view_ = std::make_unique<DiffView>();
        // A button before the view, as the diff window's bar.
        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        button_ = gtk_button_new_with_label("Bar");
        gtk_box_append(GTK_BOX(box), button_);
        gtk_box_append(GTK_BOX(box), view_->widget());
        gtk_window_set_child(window_, box);
        find_ = std::make_unique<DiffFind>(window_, *view_, std::make_unique<NeverTimer>());
        // What the diff window does with the view's folds listener.
        view_->set_folds_listener([this] { find_->folds_changed(); });
        gtk_window_set_focus(window_, button_); // the bar has the focus when the window opens
        gtk_window_present(window_);
        ASSERT_TRUE(diff_pixels::wait_drawn(view_->widget()));
        ASSERT_EQ(gtk_window_get_focus(window_), button_);
    }

    void TearDown() override {
        find_.reset();
        if (window_ != nullptr) {
            gtk_window_destroy(window_);
        }
        view_.reset();
    }

    // Shows `report` and runs the main loop until both panes have their text.
    void show(const vermilion::DiffReport& report) {
        bool done = false;
        view_->show(report, [&done] { done = true; });
        run_until(done);
        ASSERT_TRUE(done);
    }

    GtkWidget* left() { return view_->left().view(); }
    GtkWidget* right() { return view_->right().view(); }
    OwnText& text_in(GtkWidget* view) {
        return view == left() ? view_->left().text() : view_->right().text();
    }
    // Whether the search goes through the text of `view`.
    bool searches(GtkWidget* view) { return search().searched() == &text_in(view); }
    SearchController& search() { return find_->controller(); }

    // Applies `text` as the search text, as Enter does.
    void search_for(const char* text) {
        search().set_text(text);
        search().apply();
    }

    // The match count once the scan has ended; -2 while the controller has no buffer.
    int count() {
        spin_until([this] {
            const vermilion::SearchSession* session = search().session();
            return session == nullptr || session->count() >= 0;
        });
        const vermilion::SearchSession* session = search().session();
        return session != nullptr ? session->count() : -2;
    }

    // Selects the text of `view` from character `from` of line `line` to character `to` of line
    // `to_line`.
    void select(GtkWidget* view, int line, int from, int to_line, int to) {
        OwnText& text = text_in(view);
        text.select({text.line_start(line) + from, text.line_start(to_line) + to});
    }

    // The line of `view` on which `wanted` first stands, hidden text included.
    int line_of(GtkWidget* view, const char* wanted) {
        const std::string all = text_in(view).all();
        const std::size_t at = all.find(wanted);
        return at == std::string::npos
                   ? -1
                   : static_cast<int>(std::count(all.begin(), all.begin() + at, '\n'));
    }

    GtkWindow* window_ = nullptr;
    GtkWidget* button_ = nullptr; // borrowed; the window owns it
    std::unique_ptr<DiffView> view_;
    std::unique_ptr<DiffFind> find_;
};

TEST_F(DiffFindTest, BeforeEitherPaneHadTheFocusItSearchesTheRightPane) {
    show(needles());
    EXPECT_EQ(find_->searched_view(), right());
    EXPECT_EQ(find_->find_window(), nullptr); // no window before the first open()
    find_->open();
    ASSERT_NE(find_->find_window(), nullptr);
    EXPECT_TRUE(find_->is_open());
    GtkWindow* find_window = find_->find_window()->window();
    EXPECT_EQ(gtk_window_get_transient_for(find_window), window_);
    EXPECT_STREQ(gtk_window_get_title(find_window), "Find");
    EXPECT_TRUE(searches(right()));
    search_for("needle");
    EXPECT_EQ(count(), 4);
}

TEST_F(DiffFindTest, ItSearchesThePaneThatLastHadTheFocus) {
    show(needles());
    gtk_widget_grab_focus(left());
    EXPECT_EQ(find_->searched_view(), left());
    gtk_widget_grab_focus(button_); // the focus leaves the panes: the left pane stays
    EXPECT_EQ(find_->searched_view(), left());
    find_->open();
    EXPECT_TRUE(searches(left()));
    search_for("needle");
    EXPECT_EQ(count(), 3);
    // While Find is open the search moves with the focus.
    gtk_widget_grab_focus(right());
    EXPECT_EQ(find_->searched_view(), right());
    EXPECT_TRUE(searches(right()));
    EXPECT_EQ(count(), 4);
}

TEST_F(DiffFindTest, ItSearchesOnlyWhileTheFindWindowIsOpen) {
    show(needles());
    gtk_widget_grab_focus(left());
    EXPECT_EQ(search().searched(), nullptr);
    find_->open();
    search_for("needle");
    EXPECT_TRUE(searches(left()));
    gtk_widget_grab_focus(right()); // the right pane is searched from now on
    gtk_widget_grab_focus(button_); // and the focus moves on to the bar
    EXPECT_TRUE(searches(right()));
    find_->find_window()->close();
    EXPECT_FALSE(find_->is_open());
    EXPECT_EQ(search().searched(), nullptr); // the search and its highlights are off the pane
    EXPECT_EQ(gtk_window_get_focus(window_), right()); // back in the searched pane
    gtk_widget_grab_focus(left());
    EXPECT_EQ(find_->searched_view(), left());
    EXPECT_EQ(search().searched(), nullptr); // closed: the focus is noted, nothing is searched
}

TEST_F(DiffFindTest, ReopenedItSearchesTheSameTextAgain) {
    show(needles());
    find_->open();
    search_for("needle");
    EXPECT_EQ(count(), 4);
    find_->find_window()->close();
    find_->open();
    EXPECT_EQ(search().text(), "needle");
    EXPECT_EQ(search().options().text, "needle");
    EXPECT_TRUE(searches(right()));
    EXPECT_EQ(count(), 4);
}

TEST_F(DiffFindTest, ANewReportMovesTheSearchToTheNewText) {
    show(needles());
    find_->open();
    search_for("needle");
    EXPECT_EQ(count(), 4);
    show(needles()); // Refresh
    EXPECT_TRUE(searches(right()));
    EXPECT_EQ(count(), 4);
}

// Its text can change while Find is open: what is found is always in the new one.
TEST_F(DiffFindTest, TheSearchFollowsTheTextOfItsPane) {
    show(needles());
    find_->open();
    search_for("needle");
    EXPECT_EQ(count(), 4);
    show(report_of("nothing\n", "one needle\nand a needle\n"));
    EXPECT_TRUE(searches(right()));
    EXPECT_EQ(count(), 2);
    show(report_of("a needle\n", "nothing\n"));
    EXPECT_EQ(count(), 0); // the left pane is not searched
}

TEST_F(DiffFindTest, AOneLineSelectionInTheSearchedPaneBecomesTheText) {
    show(needles());
    const int line = line_of(right(), "needle 4");
    // Each pane keeps what is selected in it.
    select(left(), line, 0, line, 3);
    select(right(), line, 0, line, 6); // "needle"
    find_->open();
    EXPECT_EQ(search().text(), "needle");
    find_->find_window()->close();
    select(right(), line, 2, line + 1, 0); // over two lines: not taken
    find_->open();
    EXPECT_EQ(search().text(), "needle");
}

TEST_F(DiffFindTest, FindNextSelectsAMatchInTheSearchedPaneOnly) {
    show(needles());
    find_->open();
    search_for("needle");
    find_->find_window()->find_next();
    const vermilion::TextSelection found = text_in(right()).selection();
    EXPECT_EQ(text_in(right()).piece(found.start(), found.end()), "needle");
    EXPECT_TRUE(text_in(left()).selection().empty());
}

TEST_F(DiffFindTest, TheFindWindowGoesWithTheObjectAndTheObjectNoticesItGo) {
    show(needles());
    find_->open();
    GtkWidget* find_window = GTK_WIDGET(find_->find_window()->window());
    gtk_window_destroy(GTK_WINDOW(find_window)); // GTK destroys it (its parent went)
    EXPECT_EQ(find_->find_window(), nullptr);
    EXPECT_FALSE(find_->is_open());
    find_->open(); // a new window
    ASSERT_NE(find_->find_window(), nullptr);
    GtkWidget* again = GTK_WIDGET(find_->find_window()->window());
    g_object_add_weak_pointer(G_OBJECT(again), reinterpret_cast<gpointer*>(&again));
    find_.reset();
    EXPECT_EQ(again, nullptr); // destroyed with the object
}

TEST_F(DiffFindTest, OpeningShowsAllFoldsSoTheirTextIsFound) {
    show(folded_needles());
    ASSERT_EQ(view_->fold_count(), 3U);
    EXPECT_FALSE(view_->folds_shown());
    find_->open();
    EXPECT_TRUE(view_->folds_shown());
    search_for("needle");
    EXPECT_EQ(count(), 4);
}

TEST_F(DiffFindTest, EveryChangeOfTheFoldsStartsTheSearchAgain) {
    show(folded_needles());
    find_->open();
    search_for("needle");
    EXPECT_EQ(count(), 4);
    view_->show_all_folds(false); // the fold button folds again
    EXPECT_FALSE(view_->folds_shown());
    EXPECT_EQ(count(), 2);
    view_->open_fold(1); // a click on a marker: the fold that holds line 30
    EXPECT_EQ(count(), 3);
    view_->show_all_folds(true);
    EXPECT_EQ(count(), 4);
    // Ctrl+F again shows all folds after they were folded by hand.
    view_->show_all_folds(false);
    EXPECT_EQ(count(), 2);
    find_->open();
    EXPECT_TRUE(view_->folds_shown());
    EXPECT_EQ(count(), 4);
}

TEST_F(DiffFindTest, ANewReportWhileFindIsOpenShowsAllFolds) {
    show(folded_needles());
    find_->open();
    search_for("needle");
    EXPECT_EQ(count(), 4);
    show(folded_needles()); // Refresh
    EXPECT_EQ(view_->fold_count(), 3U);
    EXPECT_TRUE(view_->folds_shown());
    EXPECT_TRUE(searches(right()));
    EXPECT_EQ(count(), 4);
}

TEST_F(DiffFindTest, ANewReportWhileFindIsClosedStaysFolded) {
    show(folded_needles());
    find_->open();
    find_->find_window()->close();
    show(folded_needles());
    EXPECT_EQ(view_->fold_count(), 3U);
    EXPECT_FALSE(view_->folds_shown());
    EXPECT_EQ(search().searched(), nullptr);
}

// The selection rule of selected_find_text(), on a buffer of its own (no display needed).
TEST(SelectedFindTextTest, OneLineOfAtMostTwoHundredFiftySixCharactersIsTheText) {
    auto buffer = ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
    const std::string long_line(300, 'x');
    const std::string text = "first line\n" + long_line + "\n";
    gtk_text_buffer_set_text(buffer.get(), text.c_str(), -1);
    const auto select = [&buffer](int line, int from, int to_line, int to) {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_iter_at_line_offset(buffer.get(), &start, line, from);
        gtk_text_buffer_get_iter_at_line_offset(buffer.get(), &end, to_line, to);
        gtk_text_buffer_select_range(buffer.get(), &start, &end);
    };
    using vermilion::ui::kMaxFindSelectionChars;
    using vermilion::ui::selected_find_text;
    EXPECT_EQ(kMaxFindSelectionChars, 256);
    EXPECT_EQ(selected_find_text(buffer.get()), std::nullopt); // no selection
    select(0, 6, 0, 10);
    EXPECT_EQ(selected_find_text(buffer.get()), std::optional<std::string>("line"));
    select(0, 6, 1, 2); // over two lines
    EXPECT_EQ(selected_find_text(buffer.get()), std::nullopt);
    select(1, 0, 1, 256);
    EXPECT_EQ(selected_find_text(buffer.get()),
              std::optional<std::string>(long_line.substr(0, 256)));
    select(1, 0, 1, 257);
    EXPECT_EQ(selected_find_text(buffer.get()), std::nullopt);
    select(1, 256, 1, 0); // backwards: the same characters
    EXPECT_EQ(selected_find_text(buffer.get()),
              std::optional<std::string>(long_line.substr(0, 256)));
}

TEST(SelectedFindTextTest, OurOwnTextHasTheSameRule) {
    OwnText text;
    text.load("first line\n" + std::string(300, 'x') + "\n");
    using vermilion::ui::selected_find_text;
    EXPECT_EQ(selected_find_text(text), std::nullopt);
    text.select({10, 6});
    EXPECT_EQ(selected_find_text(text), std::optional<std::string>("line"));
    text.select({6, 13});
    EXPECT_EQ(selected_find_text(text), std::nullopt);
    text.select({11, 11 + 256});
    EXPECT_EQ(selected_find_text(text), std::optional<std::string>(std::string(256, 'x')));
    text.select({11, 11 + 257});
    EXPECT_EQ(selected_find_text(text), std::nullopt);
}

} // namespace
