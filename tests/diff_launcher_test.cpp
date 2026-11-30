// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the diff launcher on a real display (the tests skip without one): the one diff window
// and the comparisons shown in it, run on a worker thread.

#include "ui/diff_launcher.h"

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>
#include <gtksourceview/gtksource.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "core/diff_job.h"
#include "core/diff_messages.h"
#include "diff_pane_harness.h"
#include "diff_pixels.h"
#include "test_app.h"
#include "ui/gtkx/signal.h"

namespace {

using diff_pane_harness::buffer_of;
using diff_pane_harness::text_of;
using diff_pixels::spin_until;
using vermilion::DiffReport;
using vermilion::DiffRequest;
using vermilion::SideSource;
using vermilion::SourceKind;
using vermilion::ui::DiffLauncher;
using vermilion::ui::DiffPane;
using vermilion::ui::DiffWindow;
using vermilion::ui::kDiffComparingMessage;
using vermilion::ui::kDiffGoneMessage;

bool g_display = false;

// A side that holds `text`, named as the file on disk (left) or the text in the editor (right).
SideSource text_side(const std::string& text, bool left) {
    SideSource source;
    source.kind = SourceKind::Text;
    source.text = text;
    source.name = std::string(left ? vermilion::kDiskName : vermilion::kEditorName);
    source.place = std::string(left ? vermilion::kDiskPlace : vermilion::kEditorPlace);
    return source;
}

DiffRequest sides_of(const std::string& left, const std::string& right) {
    DiffRequest request;
    request.left = text_side(left, true);
    request.right = text_side(right, false);
    return request;
}

// What the window should show for `request`, worked out here on the main thread.
DiffReport expected_of(const DiffRequest& request) {
    return vermilion::compare_sides(vermilion::read_sides(request, {}), {});
}

std::string pane_text(const DiffPane& pane) {
    return text_of(buffer_of(pane));
}

class DiffLauncherTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        g_display = gtk_init_check();
        if (g_display) {
            gtk_source_init();
        }
    }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        // All the tests of the process share one application (test_app.h).
        static GtkApplication* const app =
            test_app::registered("io.github.adamjeremy_sk.VermilionDiffLauncherTest");
        app_ = app;
        ASSERT_NE(app_, nullptr);
        parent_ = GTK_WINDOW(gtk_window_new()); // destroyed in TearDown unless a test did
        launcher_ = std::make_unique<DiffLauncher>(app_, [this] {
            ++ticks_;
            return "10:00:0" + std::to_string(ticks_);
        });
    }

    void TearDown() override {
        launcher_.reset();
        if (parent_ != nullptr) {
            gtk_window_destroy(parent_);
        }
        std::error_code error;
        if (!folder_.empty()) {
            std::filesystem::remove_all(folder_, error);
        }
    }

    // A request over parent_ whose take() counts in takes_ and gives `left` against `right`.
    DiffLauncher::Request text_request(const std::string& left, const std::string& right) {
        DiffLauncher::Request request;
        request.parent = parent_;
        request.left_label = "On disk: a.txt";
        request.right_label = "In the editor: a.txt";
        request.take = [this, left, right]() -> std::optional<DiffRequest> {
            ++takes_;
            return sides_of(left, right);
        };
        return request;
    }

    // A new file `name` holding `text` in the test's folder; its path.
    std::string write_file(const char* name, const std::string& text) {
        if (folder_.empty()) {
            gchar* made = g_dir_make_tmp("vermilion-diff-files-XXXXXX", nullptr);
            std::unique_ptr<gchar, decltype(&g_free)> folder(made, &g_free);
            folder_ = folder ? folder.get() : "";
        }
        const std::string path = folder_ + "/" + name;
        EXPECT_TRUE(g_file_set_contents(path.c_str(), text.c_str(), -1, nullptr));
        return path;
    }

    // Runs the main loop until the comparison is in both panes.
    bool settle() {
        return spin_until([this] { return !launcher_->busy(); });
    }

    // Runs the main loop until nothing waits in it.
    static void drain() {
        spin_until([] { return g_main_context_pending(nullptr) == FALSE; });
    }

    void activate(const char* action) {
        ASSERT_TRUE(
            gtk_widget_activate_action(GTK_WIDGET(launcher_->window()->window()), action, nullptr));
    }

    std::string message() { return launcher_->window()->view().message(); }

    GtkApplication* app_ = nullptr; // the shared application, borrowed
    GtkWindow* parent_ = nullptr;
    std::unique_ptr<DiffLauncher> launcher_;
    std::string folder_;
    int ticks_ = 0; // the clock's answers so far
    int takes_ = 0; // the calls of text_request()'s take()
};

TEST(DiffTitle, TheTimeFollowsTheLabelInBrackets) {
    EXPECT_EQ(vermilion::ui::diff_title("On disk: main.cpp", "12:04:31"),
              "On disk: main.cpp (12:04:31)");
    EXPECT_EQ(vermilion::ui::diff_title("", "09:00:00"), " (09:00:00)");
}

TEST(DiffTitle, TheTimeOfDayHasTwentyFourHoursAndTwoDigitsEach) {
    g_autoptr(GDateTime) evening = g_date_time_new_utc(2026, 11, 29, 21, 5, 9.0);
    g_autoptr(GDateTime) morning = g_date_time_new_utc(2026, 1, 2, 9, 4, 3.0);
    g_autoptr(GDateTime) midnight = g_date_time_new_utc(2026, 1, 2, 0, 0, 0.0);
    EXPECT_EQ(vermilion::ui::time_of_day(evening), "21:05:09");
    EXPECT_EQ(vermilion::ui::time_of_day(morning), "09:04:03");
    EXPECT_EQ(vermilion::ui::time_of_day(midnight), "00:00:00");
}

void count_criticals(const gchar*, GLogLevelFlags, const gchar*, gpointer data) {
    ++*static_cast<int*>(data);
}

TEST(DiffTitle, NoTimeGivesAnEmptyTextWithoutACritical) {
    int criticals = 0;
    const guint handler =
        g_log_set_handler("GLib", G_LOG_LEVEL_CRITICAL, count_criticals, &criticals);
    const std::string text = vermilion::ui::time_of_day(nullptr);
    g_log_remove_handler("GLib", handler);
    EXPECT_EQ(text, "");
    EXPECT_EQ(criticals, 0);
}

TEST_F(DiffLauncherTest, ARequestOpensTheWindowOverItsParentAndShowsTheComparison) {
    EXPECT_EQ(launcher_->window(), nullptr);
    EXPECT_FALSE(launcher_->busy());
    launcher_->compare(text_request("a\nb\n", "a\nc\n"));
    DiffWindow* diff = launcher_->window();
    ASSERT_NE(diff, nullptr);
    EXPECT_TRUE(gtk_widget_get_visible(GTK_WIDGET(diff->window())));
    EXPECT_EQ(gtk_window_get_transient_for(diff->window()), parent_);
    EXPECT_EQ(diff->view().left_title(), "On disk: a.txt (10:00:01)");
    EXPECT_EQ(diff->view().right_title(), "In the editor: a.txt (10:00:01)");
    EXPECT_EQ(message(), kDiffComparingMessage);
    EXPECT_FALSE(diff->view().formats_shown());
    EXPECT_TRUE(launcher_->busy());
    EXPECT_EQ(takes_, 1);
    ASSERT_TRUE(settle());
    const DiffReport expected = expected_of(sides_of("a\nb\n", "a\nc\n"));
    EXPECT_EQ(message(), expected.message);
    EXPECT_EQ(diff->view().formats(), expected.formats);
    EXPECT_EQ(pane_text(diff->view().left()), expected.left_text);
    EXPECT_EQ(pane_text(diff->view().right()), expected.right_text);
    EXPECT_EQ(takes_, 1);
    EXPECT_EQ(ticks_, 1);
}

TEST_F(DiffLauncherTest, AnEmptyClockGivesTheLocalTime) {
    launcher_ = std::make_unique<DiffLauncher>(app_);
    launcher_->compare(text_request("a\n", "a\n"));
    const std::string title = launcher_->window()->view().left_title();
    EXPECT_TRUE(g_regex_match_simple("^On disk: a\\.txt \\([0-9]{2}:[0-9]{2}:[0-9]{2}\\)$",
                                     title.c_str(), G_REGEX_DEFAULT, G_REGEX_MATCH_DEFAULT))
        << title;
    ASSERT_TRUE(settle());
}

TEST_F(DiffLauncherTest, FileSidesAreReadFromDiskAndRefreshReadsThemAgain) {
    DiffLauncher::Request request;
    request.parent = parent_;
    request.left_label = "first.txt";
    request.right_label = "second.txt";
    const std::string first = write_file("first.txt", "one\ntwo\n");
    const std::string second = write_file("second.txt", "one\nthree\n");
    request.take = [first, second]() -> std::optional<DiffRequest> {
        DiffRequest sides;
        sides.left.kind = SourceKind::File;
        sides.left.path = first;
        sides.left.name = "\"first.txt\"";
        sides.left.place = "in first.txt";
        sides.right.kind = SourceKind::File;
        sides.right.path = second;
        sides.right.name = "\"second.txt\"";
        sides.right.place = "in second.txt";
        return sides;
    };
    launcher_->compare(std::move(request));
    ASSERT_TRUE(settle());
    EXPECT_EQ(pane_text(launcher_->window()->view().left()), "one\ntwo");
    EXPECT_EQ(pane_text(launcher_->window()->view().right()), "one\nthree");
    EXPECT_EQ(message(), "Change 1 of 1: line 2 in first.txt, line 2 in second.txt");
    std::error_code error;
    std::filesystem::remove(first, error);
    activate("win.refresh");
    ASSERT_TRUE(settle());
    EXPECT_EQ(message(), vermilion::missing_message("\"first.txt\""));
    EXPECT_EQ(pane_text(launcher_->window()->view().left()), "");
    EXPECT_EQ(launcher_->window()->view().left_title(), "first.txt (10:00:02)");
}

TEST_F(DiffLauncherTest, RefreshTakesTheSidesAgainWithANewTime) {
    DiffLauncher::Request request = text_request("", "");
    request.take = [this]() -> std::optional<DiffRequest> {
        ++takes_;
        return takes_ == 1 ? sides_of("a\n", "b\n") : sides_of("x\n", "x\n");
    };
    launcher_->compare(std::move(request));
    ASSERT_TRUE(settle());
    EXPECT_EQ(pane_text(launcher_->window()->view().left()), "a");
    activate("win.refresh");
    EXPECT_EQ(takes_, 2);
    EXPECT_EQ(launcher_->window()->view().left_title(), "On disk: a.txt (10:00:02)");
    EXPECT_EQ(launcher_->window()->view().right_title(), "In the editor: a.txt (10:00:02)");
    EXPECT_EQ(message(), kDiffComparingMessage);
    EXPECT_EQ(pane_text(launcher_->window()->view().left()), "");
    EXPECT_TRUE(launcher_->busy());
    ASSERT_TRUE(settle());
    EXPECT_EQ(message(), vermilion::identical_message());
    EXPECT_EQ(pane_text(launcher_->window()->view().left()), "x");
    EXPECT_EQ(pane_text(launcher_->window()->view().right()), "x");
}

TEST_F(DiffLauncherTest, WhenASideIsGoneRefreshSaysSoAndKeepsTheTitles) {
    DiffLauncher::Request request = text_request("", "");
    request.take = [this]() -> std::optional<DiffRequest> {
        ++takes_;
        if (takes_ == 1) {
            return sides_of("a\n", "b\n");
        }
        return std::nullopt;
    };
    launcher_->compare(std::move(request));
    EXPECT_TRUE(launcher_->busy());
    activate("win.refresh"); // while the first comparison runs
    EXPECT_EQ(takes_, 2);
    EXPECT_FALSE(launcher_->busy());
    EXPECT_EQ(message(), kDiffGoneMessage);
    EXPECT_FALSE(launcher_->window()->view().formats_shown());
    EXPECT_EQ(pane_text(launcher_->window()->view().left()), "");
    EXPECT_EQ(pane_text(launcher_->window()->view().right()), "");
    EXPECT_EQ(launcher_->window()->view().left_title(), "On disk: a.txt (10:00:01)");
    EXPECT_EQ(ticks_, 1);
    drain();
    EXPECT_EQ(message(), kDiffGoneMessage);
}

TEST_F(DiffLauncherTest, AFirstTakeThatGivesNothingShowsTheMessage) {
    DiffLauncher::Request request; // no take
    request.parent = parent_;
    launcher_->compare(std::move(request));
    ASSERT_NE(launcher_->window(), nullptr);
    EXPECT_FALSE(launcher_->busy());
    EXPECT_EQ(message(), kDiffGoneMessage);
    EXPECT_EQ(launcher_->window()->view().left_title(), "");
    EXPECT_EQ(ticks_, 0);
}

TEST_F(DiffLauncherTest, ANewRequestReusesTheWindowAndCancelsTheComparisonInProgress) {
    launcher_->compare(text_request("a\n", "b\n"));
    GtkWindow* window = launcher_->window()->window();
    bool destroyed = false;
    vermilion::gtkx::SignalConnection watch_window = vermilion::gtkx::connect<void(GtkWidget*)>(
        GTK_WIDGET(window), "destroy", [&destroyed](GtkWidget*) { destroyed = true; });
    launcher_->compare(text_request("same\n", "same\n"));
    EXPECT_FALSE(destroyed);
    EXPECT_EQ(launcher_->window()->window(), window);
    // Every message the status line shows from here on, in order.
    std::vector<std::string> seen;
    const auto watch = [this, &seen] {
        const std::string now = message();
        if (seen.empty() || seen.back() != now) {
            seen.push_back(now);
        }
        return !launcher_->busy();
    };
    ASSERT_TRUE(spin_until(watch));
    spin_until([&watch] {
        watch();
        return g_main_context_pending(nullptr) == FALSE;
    });
    EXPECT_EQ(seen, (std::vector<std::string>{std::string(kDiffComparingMessage),
                                              vermilion::identical_message()}));
    EXPECT_EQ(pane_text(launcher_->window()->view().left()), "same");
    activate("win.refresh");
    EXPECT_EQ(takes_, 3); // the second request's take, again
    ASSERT_TRUE(settle());
}

TEST_F(DiffLauncherTest, ClosingTheWindowDropsTheComparisonInProgress) {
    launcher_->compare(text_request("a\n", "b\n"));
    EXPECT_TRUE(launcher_->busy());
    activate("win.close");
    EXPECT_EQ(launcher_->window(), nullptr);
    EXPECT_FALSE(launcher_->busy());
    drain();
    EXPECT_EQ(launcher_->window(), nullptr);
    // The next request opens a new window.
    launcher_->compare(text_request("b\n", "b\n"));
    ASSERT_NE(launcher_->window(), nullptr);
    ASSERT_TRUE(settle());
    EXPECT_EQ(message(), vermilion::identical_message());
}

TEST_F(DiffLauncherTest, DestroyingTheParentClosesTheWindow) {
    launcher_->compare(text_request("a\n", "b\n"));
    gtk_window_destroy(parent_); // Quit
    parent_ = nullptr;
    EXPECT_EQ(launcher_->window(), nullptr);
    EXPECT_FALSE(launcher_->busy());
    drain();
    EXPECT_EQ(launcher_->window(), nullptr);
}

TEST_F(DiffLauncherTest, DestroyingTheLauncherClosesTheWindow) {
    launcher_->compare(text_request("a\n", "b\n"));
    bool destroyed = false;
    vermilion::gtkx::SignalConnection watch = vermilion::gtkx::connect<void(GtkWidget*)>(
        GTK_WIDGET(launcher_->window()->window()), "destroy",
        [&destroyed](GtkWidget*) { destroyed = true; });
    launcher_.reset();
    EXPECT_TRUE(destroyed);
    drain();
}

} // namespace
