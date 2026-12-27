// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of what the document tabs tell their listener, crash recovery, on a real display (they skip
// without one): a tab that closes, how long its text is, and where a recovered document's file was.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "core/document_list.h"
#include "core/file_place.h"
#include "flow/document_observer.h"
#include "test_resource.h"
#include "ui/document_tabs.h"
#include "ui/editor_page.h"

namespace {

using vermilion::DocumentId;
using vermilion::FilePlace;
using vermilion::ui::DocumentTabs;

bool g_display = false; // GTK says yes when it is asked a second time

class Listener : public vermilion::DocumentObserver {
public:
    void document_edited(DocumentId /*id*/, std::uint64_t chars) override {
        told.push_back("edited " + std::to_string(chars));
    }
    void document_modified(DocumentId /*id*/, bool modified) override {
        told.emplace_back(modified ? "modified" : "unmodified");
    }
    void document_saved(DocumentId /*id*/) override {}
    void document_reloading(DocumentId /*id*/) override {}
    void document_synced(DocumentId /*id*/,
                         std::optional<vermilion::FileVersion> /*time*/) override {}
    void document_place(DocumentId /*id*/, const FilePlace& place) override {
        told.push_back("place " + place.target);
    }
    void document_deleted_on_disk(DocumentId /*id*/, std::uint64_t chars) override {
        told.push_back("deleted " + std::to_string(chars));
    }
    void document_closing(DocumentId id) override {
        told.push_back("closing " + std::to_string(id) +
                       (has_page && has_page(id) ? "" : ", late"));
    }

    std::vector<std::string> told;
    std::function<bool(DocumentId)> has_page;
};

class TabsRecoveryTest : public ::testing::Test {
protected:
    static std::string& cache() {
        static std::string folder;
        return folder;
    }

    static void SetUpTestSuite() {
        std::unique_ptr<gchar, decltype(&g_free)> made(
            g_dir_make_tmp("vermilion-tabs-XXXXXX", nullptr), &g_free);
        if (made) {
            cache() = made.get();
            g_setenv("XDG_CACHE_HOME", made.get(), TRUE);
        }
        g_display = gtk_init_check();
        if (g_display) {
            test_resource::register_once();
        }
    }

    static void TearDownTestSuite() {
        std::error_code error;
        std::filesystem::remove_all(cache(), error);
    }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        tabs_ = std::make_unique<DocumentTabs>(
            list_, DocumentTabs::Callbacks{
                       [] {},
                       [](DocumentId) {},
                       [](const std::string&) {},
                       [](const std::string&, const std::string&) {},
                       [](DocumentId, vermilion::DocumentSaver::Outcome, const std::string&) {},
                       [](DocumentId) {},
                       {}});
        tabs_->set_observer(&listener_);
        listener_.has_page = [this](DocumentId id) { return tabs_->editor(id) != nullptr; };
    }

    void TearDown() override {
        if (tabs_) {
            tabs_->set_observer(nullptr);
        }
    }

    vermilion::DocumentList list_;
    Listener listener_;
    std::unique_ptr<DocumentTabs> tabs_; // after what it uses
};

TEST_F(TabsRecoveryTest, AClosingTabIsToldWhileItsPageIsThere) {
    tabs_->add_untitled();
    const DocumentId first = *list_.active();
    tabs_->add_untitled();
    const DocumentId second = *list_.active();
    listener_.told.clear();
    tabs_->close(first);
    tabs_->close(second);
    EXPECT_EQ(listener_.told, (std::vector<std::string>{"closing " + std::to_string(first),
                                                        "closing " + std::to_string(second)}));
}

TEST_F(TabsRecoveryTest, ARecoveredDocumentTellsWhereItsFileWas) {
    DocumentTabs::Recovered recovered;
    recovered.path = cache() + "/link.txt";
    recovered.place.target = cache() + "/kept/notes.txt";
    recovered.text = "h\u00e9llo";
    const DocumentId id = tabs_->add_recovered(recovered);
    EXPECT_EQ(listener_.told,
              (std::vector<std::string>{"modified", "place " + cache() + "/kept/notes.txt"}));
    listener_.told.clear();
    tabs_->note_deleted_on_disk(id);
    EXPECT_EQ(listener_.told, std::vector<std::string>{"deleted 5"}) << "characters, not bytes";
}

} // namespace
