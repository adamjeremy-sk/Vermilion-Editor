// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of what the document tabs tell their listener, crash recovery, on a real display (they skip
// without one): a tab that closes, how long its text is, and where a recovered document's file was.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>
#include <sys/stat.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "core/document_list.h"
#include "core/file_hash.h"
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
                         std::optional<vermilion::CopyVersion> /*time*/) override {}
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

// Its text can be merged with the file when the copy names the version that is still there.
TEST_F(TabsRecoveryTest, ARecoveredDocumentKnowsTheTextItWasMadeFrom) {
    const std::string path = cache() + "/base.txt";
    ASSERT_TRUE(g_file_set_contents(path.c_str(), "one\r\ntwo\r\n", -1, nullptr));
    struct stat now {};
    ASSERT_EQ(stat(path.c_str(), &now), 0);
    const auto us = [](const timespec& at) {
        return static_cast<std::int64_t>(at.tv_sec) * 1000000 + at.tv_nsec / 1000;
    };
    enum class Copy { Names, NamesAnother, WasOnlyKept }; // the version that the copy names
    for (const Copy copy : {Copy::Names, Copy::NamesAnother, Copy::WasOnlyKept}) {
        const bool changed = copy != Copy::Names;
        DocumentTabs::Recovered recovered;
        recovered.path = path;
        recovered.text = "mine\none\ntwo\n";
        vermilion::CopyVersion version;
        version.mtime_us = us(now.st_mtim) - (copy == Copy::NamesAnother ? 5000000 : 0);
        version.changed_us = us(now.st_ctim);
        version.size = static_cast<std::uint64_t>(now.st_size);
        version.made_from = copy != Copy::WasOnlyKept;
        recovered.file_version = version;
        const DocumentId id = tabs_->add_recovered(recovered);
        const gint64 end = g_get_monotonic_time() + (changed ? 300 : 5000) * 1000;
        while (g_get_monotonic_time() < end && tabs_->editor(id)->merge_base() == nullptr) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(1000);
        }
        if (changed) {
            EXPECT_EQ(tabs_->editor(id)->merge_base(), nullptr);
        } else {
            ASSERT_NE(tabs_->editor(id)->merge_base(), nullptr);
            EXPECT_EQ(*tabs_->editor(id)->merge_base(), "one\ntwo\n");
        }
        tabs_->close(id);
    }
}

TEST_F(TabsRecoveryTest, AFileThatAnotherTabHasGivesAnUntitledDocument) {
    DocumentTabs::Recovered recovered;
    recovered.path = cache() + "/link.txt";
    recovered.text = "text";
    recovered.open_already = true; // under the name that the link leads to
    const DocumentId id = tabs_->add_recovered(recovered);
    EXPECT_TRUE(list_.find(id)->path.empty());
    EXPECT_TRUE(list_.find(id)->modified);
    EXPECT_EQ(tabs_->editor(id)->text(), "text");
}

// As by chmod: the times are others, but the bytes are the ones that the copy names.
TEST_F(TabsRecoveryTest, AFileWithTheSameBytesIsTheVersionOfTheCopy) {
    const std::string path = cache() + "/touched.txt";
    const std::string bytes = "one\n";
    ASSERT_TRUE(g_file_set_contents(path.c_str(), bytes.c_str(), -1, nullptr));
    const vermilion::HashKey key{3, 4}; // of the process that made the copy
    vermilion::StreamHasher hasher(key);
    hasher.update(bytes.data(), bytes.size());
    // The last one: a version that the person only chose to write over is no base of a merge.
    for (const auto& [same, made_from] :
         {std::pair(true, true), std::pair(false, true), std::pair(true, false)}) {
        DocumentTabs::Recovered recovered;
        recovered.path = path;
        recovered.text = "mine\n";
        recovered.file_version =
            vermilion::CopyVersion(vermilion::FileVersion(1000000, 1000000, 4), made_from);
        recovered.file_version->content =
            vermilion::KeptHash{key, hasher.digest() + (same ? 0U : 1U)};
        const DocumentId id = tabs_->add_recovered(recovered);
        const gint64 end = g_get_monotonic_time() + (same ? 5000 : 300) * 1000;
        while (g_get_monotonic_time() < end && tabs_->editor(id)->baseline()->stamp.time_only) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(1000);
        }
        const vermilion::FileStamp stamp = tabs_->editor(id)->baseline()->stamp;
        EXPECT_EQ(stamp.time_only, !same);
        EXPECT_EQ(stamp.hash.has_value(), same) << "then a save compares with it";
        EXPECT_EQ(tabs_->editor(id)->merge_base() != nullptr, same && made_from);
        tabs_->close(id);
    }
}

} // namespace
