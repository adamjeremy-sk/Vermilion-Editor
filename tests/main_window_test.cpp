// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the real main window on a real display (they skip without one), in folders of their own:
// that its parts are joined. Files are opened, the window is closed, and the next one starts with
// the same tabs; the recent files are kept, also those of many files that opened in a row.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#include "core/editor_program.h"
#include "core/editor_settings.h"
#include "core/last_tabs.h"
#include "core/recent_files.h"
#include "core/reopen_plan.h"
#include "core/settings_file.h"
#include "gtkx/signal.h"
#include "test_resource.h"
#include "ui/diff_launcher.h"
#include "ui/main_window.h"
#include "ui/manual_library.h"
#include "ui/own_view.h"
#include "ui/own_view_input.h"

namespace {

namespace fs = std::filesystem;
using vermilion::SettingsFile;
using vermilion::ui::MainWindow;
using Names = std::vector<std::string>;

std::string& root() {
    static std::string folder;
    return folder;
}

void collect(GtkWidget* widget, const std::function<void(GtkWidget*)>& take) {
    take(widget);
    for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
         child = gtk_widget_get_next_sibling(child)) {
        collect(child, take);
    }
}

bool g_display = false; // GTK says yes when it is asked a second time

class MainWindowTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        std::unique_ptr<gchar, decltype(&g_free)> made(
            g_dir_make_tmp("vermilion-window-XXXXXX", nullptr), &g_free);
        ASSERT_TRUE(made);
        root() = made.get();
        for (const char* name :
             {"XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_CACHE_HOME", "XDG_DATA_HOME"}) {
            const std::string folder = root() + "/" + name;
            fs::create_directory(folder);
            g_setenv(name, folder.c_str(), TRUE);
        }
        g_display = gtk_init_check();
        if (g_display) {
            test_resource::register_once();
        }
    }

    static void TearDownTestSuite() {
        std::error_code error;
        fs::remove_all(root(), error);
    }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        app_ = vermilion::gtkx::ObjectPtr<GtkApplication>::adopt(
            gtk_application_new("io.github.vermilion_test.Window", G_APPLICATION_NON_UNIQUE));
        ASSERT_TRUE(g_application_register(G_APPLICATION(app_.get()), nullptr, nullptr));
        g_application_hold(G_APPLICATION(app_.get()));
        manual_ = std::make_unique<vermilion::ui::ManualLibrary>();
        diff_ = std::make_unique<vermilion::ui::DiffLauncher>(app_.get());
    }

    void TearDown() override {
        if (window_) {
            gtk_window_destroy(window_->window());
        }
        diff_.reset();
    }

    static std::string file(const std::string& name) {
        std::ofstream(root() + "/" + name) << "text of " << name << "\n";
        return root() + "/" + name;
    }

    // A new window, as the program makes it.
    void start(bool plain) {
        auto recent = MainWindow::install_menus_and_shortcuts(app_.get());
        window_ = std::make_unique<MainWindow>(app_.get(), nullptr, nullptr, *manual_, *diff_,
                                               recent.get());
        gone_ = vermilion::gtkx::connect<void(GtkWidget*)>(window_->window(), "destroy",
                                                           [this](GtkWidget*) { window_.reset(); });
        window_->present();
        window_->start(plain);
    }

    void quit() {
        gtk_window_close(window_->window());
        EXPECT_TRUE(until([this] { return window_ == nullptr; }));
    }

    static bool until(const std::function<bool()>& done, int most_ms = 10000) {
        const gint64 end = g_get_monotonic_time() + most_ms * gint64(1000);
        while (!done() && g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
        return done();
    }

    // The names of the tabs, the one in front with a star behind it.
    Names tabs() const {
        Names names;
        GtkWidget* notebook = nullptr;
        collect(GTK_WIDGET(window_->window()), [&notebook](GtkWidget* widget) {
            notebook = notebook == nullptr && GTK_IS_NOTEBOOK(widget) ? widget : notebook;
        });
        for (int i = 0; notebook != nullptr && i < gtk_notebook_get_n_pages(GTK_NOTEBOOK(notebook));
             ++i) {
            GtkWidget* page = gtk_notebook_get_nth_page(GTK_NOTEBOOK(notebook), i);
            std::string name;
            collect(gtk_notebook_get_tab_label(GTK_NOTEBOOK(notebook), page),
                    [&name](GtkWidget* widget) {
                        name += name.empty() && GTK_IS_LABEL(widget)
                                    ? gtk_label_get_text(GTK_LABEL(widget))
                                    : "";
                    });
            names.push_back(
                name + (gtk_notebook_get_current_page(GTK_NOTEBOOK(notebook)) == i ? "*" : ""));
        }
        return names;
    }

    static Names kept_tabs() {
        SettingsFile state(vermilion::default_state_path());
        state.load();
        Names names;
        for (const std::string& path :
             vermilion::plan_reopen(
                 vermilion::load_last_tabs(state, vermilion::program().group.c_str()))
                 .paths) {
            names.push_back(fs::path(path).filename().string());
        }
        return names;
    }

    vermilion::gtkx::ObjectPtr<GtkApplication> app_;
    std::unique_ptr<vermilion::ui::ManualLibrary> manual_;
    std::unique_ptr<vermilion::ui::DiffLauncher> diff_;
    std::unique_ptr<MainWindow> window_; // after what it uses
    vermilion::gtkx::SignalConnection gone_;
};

TEST_F(MainWindowTest, TheTabsOfAQuitComeBackAtTheNextStart) {
    SettingsFile settings(SettingsFile::default_path());
    vermilion::EditorSettings chosen = vermilion::load_settings(settings);
    chosen.start_choice = vermilion::StartChoice::ReopenTabs;
    vermilion::store_settings(chosen, settings);
    ASSERT_TRUE(settings.save());
    const std::vector<std::string> files = {file("a.txt"), file("b.txt")};
    start(false);
    window_->open_command_line(files, {}, true);
    EXPECT_TRUE(until([this] { return tabs() == Names{"a.txt", "b.txt*"}; }))
        << "the blank page has made way";
    quit();
    EXPECT_EQ(kept_tabs(), (Names{"a.txt", "b.txt"}));
    start(true);
    EXPECT_TRUE(until([this] { return tabs() == Names{"a.txt", "b.txt*"}; }));
    quit();
    EXPECT_EQ(kept_tabs(), (Names{"a.txt", "b.txt"}));
}

TEST_F(MainWindowTest, TheRecentFilesOfALongRowAreKeptAtAQuit) {
    std::vector<std::string> files;
    for (int i = 0; i < 30; ++i) {
        files.push_back(file("r" + std::to_string(i) + ".txt"));
    }
    start(false);
    window_->open_command_line(files, {}, true);
    ASSERT_TRUE(until([this] { return tabs().size() == 30U && tabs().back() == "r29.txt*"; }));
    quit();
    SettingsFile state(vermilion::default_state_path());
    state.load();
    const auto recent = vermilion::load_recent(state, vermilion::program().group.c_str());
    ASSERT_FALSE(recent.empty());
    EXPECT_NE(vermilion::recent_entries(recent).front().uri.find("r29.txt"), std::string::npos);
}

// What somebody types stays where they type it, whatever files come by themselves meanwhile.
TEST_F(MainWindowTest, FilesThatComeWhileSomebodyTypesOpenBehind) {
    start(false);
    window_->open_command_line({file("typed.txt")}, {}, true);
    ASSERT_TRUE(until([this] { return tabs() == Names{"typed.txt*"}; }));
    if (!until([this] { return gtk_window_is_active(window_->window()) != FALSE; })) {
        GTEST_SKIP() << "the display gives no window the keyboard";
    }
    GtkWidget* view = gtk_window_get_focus(window_->window());
    ASSERT_TRUE(view != nullptr && vermilion::ui::is_own_view(view));
    const auto press = [view] {
        return vermilion::ui::own_view_key(view, GDK_KEY_Return, GdkModifierType(0));
    };
    ASSERT_TRUE(until(press)); // it takes none before the file is in
    window_->open_command_line({file("one.txt"), file("two.txt")}, {}, false);
    // Somebody types on. One key alone counts for a second, and a slow machine, which draws its
    // first window, needed longer than that for the files.
    ASSERT_TRUE(until([&] {
        press();
        return tabs().size() == 3U;
    }));
    until([] { return false; }, 300);
    const Names now = tabs();
    EXPECT_NE(std::find_if(now.begin(), now.end(),
                           [](const std::string& name) {
                               return name.find("typed.txt") != std::string::npos &&
                                      name.back() == '*';
                           }),
              now.end())
        << ::testing::PrintToString(now);
}

} // namespace
