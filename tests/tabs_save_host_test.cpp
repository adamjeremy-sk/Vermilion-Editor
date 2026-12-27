// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests the window's side of saving and opening on a real display: what SaveController reaches
// through TabsSaveHost, and the dialogs, also when their owners go while they are open.

#include "ui/tabs_save_host.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/document_list.h"
#include "core/text_format.h"
#include "flow/save_controller.h"
#include "gtkx/object_ptr.h"
#include "test_environment.h"
#include "test_resource.h"
#include "ui/document_tabs.h"
#include "ui/editor_page.h"
#include "ui/open_dialog.h"

namespace {

using vermilion::DocumentId;
using vermilion::DocumentList;
using vermilion::DocumentSaver;
using vermilion::SaveController;
using vermilion::ui::DocumentTabs;
using vermilion::ui::OpenDialog;
using vermilion::ui::TabsSaveHost;

bool g_display = false;

bool pump_until(const std::function<bool()>& done, int limit_ms = 10000) {
    const gint64 end = g_get_monotonic_time() + static_cast<gint64>(limit_ms) * 1000;
    while (!done() && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(500);
    }
    return done();
}

// Whether a label with this text is somewhere in the widget.
bool shows(GtkWidget* widget, const std::string& text) {
    if (GTK_IS_LABEL(widget) && gtk_label_get_text(GTK_LABEL(widget)) == text) {
        return true;
    }
    for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
         child = gtk_widget_get_next_sibling(child)) {
        if (shows(child, text)) {
            return true;
        }
    }
    return false;
}

// Whether GTK's file dialog has filled its path bar with the folders: until then it waits for what
// it has asked about them, and closed at that moment it logs critical lines (seen with GTK 4.14
// alone), which no person is quick enough for.
bool path_bar_filled(GtkWidget* widget, bool inside = false) {
    inside = inside || std::string(G_OBJECT_TYPE_NAME(widget)) == "GtkPathBar";
    if (inside && GTK_IS_LABEL(widget) && *gtk_label_get_text(GTK_LABEL(widget)) != '\0') {
        return true;
    }
    for (GtkWidget* child = gtk_widget_get_first_child(widget); child != nullptr;
         child = gtk_widget_get_next_sibling(child)) {
        if (path_bar_filled(child, inside)) {
            return true;
        }
    }
    return false;
}

class SaveHostTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        test_environment::cache_folder();
        test_environment::use_gtk_dialogs();
        g_display = gtk_init_check();
        if (g_display) {
            test_resource::register_once();
        }
    }
    static void TearDownTestSuite() { test_environment::remove_cache_folder(); }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        parent_ = GTK_WINDOW(gtk_window_new()); // toplevel; destroyed in TearDown
        DocumentTabs::Callbacks callbacks{};
        callbacks.changed = [] {};
        callbacks.close_requested = [](DocumentId) {};
        callbacks.message = [](const std::string&) {};
        callbacks.load_failed = [](const std::string&, const std::string&) {};
        callbacks.saved = [](DocumentId, DocumentSaver::Outcome, const std::string&) {};
        tabs_ = std::make_unique<DocumentTabs>(list_, std::move(callbacks));
        gtk_window_set_child(parent_, tabs_->widget());
        gtk_window_present(parent_);
        host_ = std::make_unique<TabsSaveHost>(parent_, *tabs_);
        SaveController::Callbacks events;
        events.changed = [] {};
        events.message = [this](const std::string& text) { messages_.push_back(text); };
        events.error = [](const std::string&, const std::string&) {};
        saves_ = std::make_unique<SaveController>(*host_, list_, std::move(events), 200);
        tabs_->add_untitled();
        id_ = *list_.active();
    }

    void TearDown() override {
        saves_.reset();
        host_.reset();
        tabs_.reset();
        if (parent_ != nullptr) {
            gtk_window_destroy(parent_);
        }
        pump_until([] { return false; }, 50);
    }

    // The window that is shown beside the parent, if there is one (borrowed).
    GtkWindow* dialog() const {
        GListModel* windows = gtk_window_get_toplevels(); // borrowed
        for (guint i = 0; i < g_list_model_get_n_items(windows); ++i) {
            const auto window = vermilion::gtkx::ObjectPtr<GtkWindow>::adopt(
                static_cast<GtkWindow*>(g_list_model_get_item(windows, i)));
            if (window.get() != parent_ && gtk_widget_get_visible(GTK_WIDGET(window.get()))) {
                return window.get();
            }
        }
        return nullptr;
    }
    bool dialog_comes() const {
        const bool filled = pump_until([this] {
            GtkWindow* shown = dialog();
            return shown != nullptr && path_bar_filled(GTK_WIDGET(shown));
        });
        pump_until([] { return false; }, 300);
        return filled;
    }
    bool dialog_goes() const {
        return pump_until([this] { return dialog() == nullptr; });
    }

    GtkWindow* parent_ = nullptr;
    DocumentList list_;
    std::unique_ptr<DocumentTabs> tabs_;
    std::unique_ptr<TabsSaveHost> host_;    // after tabs_, which it uses
    std::unique_ptr<SaveController> saves_; // after its host
    DocumentId id_ = 0;
    std::vector<std::string> messages_;
};

TEST_F(SaveHostTest, ADismissedSaveAsIsAnsweredAndCanBeAskedForAgain) {
    std::optional<bool> saved;
    saves_->save_as(id_, [&saved](bool well) { saved = well; });
    ASSERT_TRUE(dialog_comes());
    gtk_window_close(dialog());
    ASSERT_TRUE(pump_until([&saved] { return saved.has_value(); }));
    EXPECT_FALSE(*saved);
    ASSERT_TRUE(dialog_goes());
    saves_->save_as(id_);
    EXPECT_TRUE(dialog_comes());
}

TEST_F(SaveHostTest, TheSaveAsDialogGoesWithItsOwnersAndTellsNobody) {
    int told = 0;
    saves_->save_as(id_, [&told](bool) { ++told; });
    ASSERT_TRUE(dialog_comes());
    saves_.reset();
    host_.reset();
    EXPECT_TRUE(dialog_goes());
    EXPECT_EQ(told, 0);
}

TEST_F(SaveHostTest, AnAnswerMayDestroyTheOwners) {
    saves_->save_as(id_, [this](bool) {
        saves_.reset();
        host_.reset();
    });
    ASSERT_TRUE(dialog_comes());
    gtk_window_close(dialog());
    EXPECT_TRUE(pump_until([this] { return host_ == nullptr; }));
}

TEST_F(SaveHostTest, TheOpenDialogGoesWithItsOwner) {
    int told = 0;
    auto open = std::make_unique<OpenDialog>(
        parent_,
        OpenDialog::Callbacks{[&told](const std::string&) { ++told; },
                              [&told](const std::string&, const std::string&) { ++told; }});
    open->show();
    ASSERT_TRUE(dialog_comes());
    open.reset();
    EXPECT_TRUE(dialog_goes());
    EXPECT_EQ(told, 0);
}

// Replace All holds the page: half of its work must not reach the file.
TEST_F(SaveHostTest, ALockedPageIsNotSaved) {
    const std::string path = test_environment::cache_folder() + "/locked.txt";
    ASSERT_TRUE(list_.set_path(id_, path, "locked.txt"));
    tabs_->editor(id_)->set_locked(true);
    ASSERT_TRUE(host_->page(id_));
    EXPECT_TRUE(host_->page(id_)->busy);
    EXPECT_FALSE(host_->page(id_)->saving);
    std::optional<bool> saved;
    saves_->save(id_, [&saved](bool well) { saved = well; });
    EXPECT_EQ(saved, std::optional<bool>(false));
    EXPECT_EQ(messages_.size(), 1U);
    EXPECT_FALSE(tabs_->editor(id_)->saving());
    tabs_->editor(id_)->set_locked(false);
    EXPECT_FALSE(host_->page(id_)->busy);
}

TEST_F(SaveHostTest, ANewNameReachesTheTabAndTheColours) {
    ASSERT_TRUE(list_.set_path(id_, "/d/new.cpp", "new.cpp"));
    EXPECT_FALSE(shows(tabs_->editor(id_)->tab(), "new.cpp"));
    host_->refresh_tab(id_);
    EXPECT_TRUE(shows(tabs_->editor(id_)->tab(), "new.cpp"));
    host_->guess_language(id_, "/d/new.cpp");
    EXPECT_EQ(tabs_->editor(id_)->status().language, "C++");
}

TEST_F(SaveHostTest, ADocumentWithoutAPageDoesNothing) {
    const DocumentId none = id_ + 100;
    EXPECT_FALSE(host_->page(none));
    EXPECT_EQ(host_->undecided(none), 0U);
    host_->save(none, "/d/x", vermilion::TextFormat{}, false, false);
    host_->guess_language(none, "/d/x");
    host_->hide_banner(none);
    host_->refresh_tab(none);
    host_->close(none);
    EXPECT_EQ(list_.records().size(), 1U);
}

} // namespace
