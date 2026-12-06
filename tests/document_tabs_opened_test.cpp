// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of DocumentTabs::add_file's id and of Callbacks::opened, on a real display (they skip
// without one): only the first load of a file that add_file opened tells the window.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>
#include <gtksourceview/gtksource.h>

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "core/document_list.h"
#include "core/open_timing.h"
#include "core/text_format.h"
#include "core/text_scan.h"
#include "ui/document_tabs.h"
#include "vermilion_resources.h"

namespace {

namespace fs = std::filesystem;
using vermilion::DocumentId;
using vermilion::DocumentList;
using vermilion::LoadTimes;
using vermilion::ScanResult;
using vermilion::TextEncoding;
using vermilion::ui::DocumentTabs;

bool g_display = false;

// The test's own folder: the cache (the scheme file is written there) and the files it opens.
std::string& test_root() {
    static std::string root;
    return root;
}

bool pump_until(const std::function<bool()>& done) {
    gint64 end = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
    while (!done() && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(1000);
    }
    return done();
}

void pump_for(int ms) {
    gint64 end = g_get_monotonic_time() + static_cast<gint64>(ms) * 1000;
    while (g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(1000);
    }
}

// Writes `bytes` to a new file in the test's folder and returns its path.
std::string write_file(const std::string& name, const std::string& bytes) {
    const std::string path = (fs::path(test_root()) / name).string();
    std::ofstream out(path, std::ios::binary);
    out << bytes;
    return path;
}

ScanResult scan_of(const std::string& bytes) {
    vermilion::TextScanner scanner;
    scanner.feed(bytes.data(), bytes.size());
    return scanner.finish();
}

class TabsOpenedTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        gchar* made = g_dir_make_tmp("vermilion-opened-XXXXXX", nullptr);
        std::unique_ptr<gchar, decltype(&g_free)> folder(made, &g_free);
        if (folder) {
            test_root() = folder.get();
            g_setenv("XDG_CACHE_HOME", test_root().c_str(), TRUE);
        }
        g_display = gtk_init_check();
        if (g_display) {
            gtk_source_init();
            vermilion_register_resource();
        }
    }

    static void TearDownTestSuite() {
        std::error_code error;
        fs::remove_all(test_root(), error);
    }

    void SetUp() override {
        if (!g_display) {
            GTEST_SKIP() << "no display";
        }
        tabs = std::make_unique<DocumentTabs>(list, callbacks(true));
    }

    // The tabs' callbacks; `with_opened` false leaves Callbacks::opened empty.
    DocumentTabs::Callbacks callbacks(bool with_opened) {
        DocumentTabs::Callbacks result{
            [] {},
            [](DocumentId) {},
            [this](const std::string& line) { events.push_back("message:" + line); },
            [this](const std::string&, const std::string&) { ++failed; },
            [](DocumentId, vermilion::ui::DocumentSaver::Outcome, const std::string&) {},
            [](DocumentId) {},
            {}};
        if (with_opened) {
            result.opened = [this](DocumentId id) {
                opened.push_back(id);
                events.push_back("opened");
            };
        }
        return result;
    }

    // Whether no page is loading.
    bool idle() const {
        for (const vermilion::DocumentRecord& record : list.records()) {
            const vermilion::ui::EditorPage* page = tabs->editor(record.id); // borrowed
            if (page != nullptr && page->loading()) {
                return false;
            }
        }
        return true;
    }

    DocumentList list;
    std::unique_ptr<DocumentTabs> tabs; // after list, which it uses
    std::vector<DocumentId> opened;
    std::vector<std::string> events;
    int failed = 0;
};

TEST_F(TabsOpenedTest, AddFileReturnsTheNewDocument) {
    const std::string path = write_file("new.txt", "one\n");
    const std::optional<DocumentId> id = tabs->add_file(path, "new.txt", scan_of("one\n"));
    ASSERT_TRUE(id.has_value());
    const vermilion::DocumentRecord* record = list.find(*id);
    ASSERT_NE(record, nullptr);
    EXPECT_EQ(record->path, path);
    EXPECT_EQ(list.active(), id);
    EXPECT_TRUE(pump_until([this] { return idle(); }));
}

TEST_F(TabsOpenedTest, AnOpenFileReturnsNothingAndItsTabIsSelected) {
    const std::string path = write_file("twice.txt", "two\n");
    const std::optional<DocumentId> first = tabs->add_file(path, "twice.txt", scan_of("two\n"));
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(pump_until([this] { return idle(); }));
    tabs->add_untitled();
    EXPECT_NE(list.active(), first);
    EXPECT_EQ(tabs->add_file(path, "twice.txt", scan_of("two\n")), std::nullopt);
    EXPECT_EQ(list.active(), first);
    EXPECT_EQ(list.records().size(), 2u);
    pump_for(100);
    EXPECT_EQ(opened, (std::vector<DocumentId>{*first}));
}

TEST_F(TabsOpenedTest, OpenedOnceWhenTheFirstLoadHasEnded) {
    const std::string path = write_file("first.txt", "first\n");
    const std::optional<DocumentId> id = tabs->add_file(path, "first.txt", scan_of("first\n"));
    ASSERT_TRUE(id.has_value());
    EXPECT_TRUE(opened.empty());
    ASSERT_TRUE(pump_until([this] { return !opened.empty(); }));
    pump_for(100);
    EXPECT_EQ(opened, (std::vector<DocumentId>{*id}));
    // The "Opened" line comes first.
    ASSERT_GE(events.size(), 2u);
    EXPECT_EQ(events.back(), "opened");
    EXPECT_EQ(events[events.size() - 2].rfind("message:Opened ", 0), 0u);
}

TEST_F(TabsOpenedTest, AReadOnlyLoadCountsAsOpened) {
    // Bytes that are not UTF-8 loaded as UTF-8: the page shows escapes and becomes read-only.
    const std::string bytes = "a\xff"
                              "b\n";
    const std::string path = write_file("odd.txt", bytes);
    ScanResult scan = scan_of(bytes);
    scan.format.encoding = TextEncoding::Utf8;
    const std::optional<DocumentId> id = tabs->add_file(path, "odd.txt", scan);
    ASSERT_TRUE(id.has_value());
    ASSERT_TRUE(pump_until([this] { return !opened.empty(); }));
    EXPECT_EQ(opened, (std::vector<DocumentId>{*id}));
    const vermilion::DocumentRecord* record = list.find(*id);
    ASSERT_NE(record, nullptr);
    EXPECT_TRUE(record->read_only);
}

TEST_F(TabsOpenedTest, NotOpenedWhenTheLoadFails) {
    const std::string path = (fs::path(test_root()) / "missing.txt").string();
    const std::optional<DocumentId> id = tabs->add_file(path, "missing.txt", scan_of(""));
    ASSERT_TRUE(id.has_value());
    ASSERT_TRUE(pump_until([this] { return failed == 1; }));
    pump_for(100);
    EXPECT_TRUE(opened.empty());
    EXPECT_TRUE(list.empty());
}

TEST_F(TabsOpenedTest, NotOpenedAgainAfterReopenAs) {
    const std::string path = write_file("again.txt", "again\n");
    const std::optional<DocumentId> id = tabs->add_file(path, "again.txt", scan_of("again\n"));
    ASSERT_TRUE(id.has_value());
    ASSERT_TRUE(pump_until([this] { return !opened.empty() && idle(); }));
    const std::size_t lines = events.size();
    tabs->reopen(*id, TextEncoding::Latin1);
    ASSERT_TRUE(pump_until([this, lines] { return events.size() > lines && idle(); }));
    pump_for(100);
    EXPECT_EQ(opened, (std::vector<DocumentId>{*id}));
    EXPECT_EQ(events.back().rfind("message:Opened ", 0), 0u);
}

TEST_F(TabsOpenedTest, NotOpenedAgainAfterAReload) {
    const std::string path = write_file("reload.txt", "old\n");
    const std::optional<DocumentId> id = tabs->add_file(path, "reload.txt", scan_of("old\n"));
    ASSERT_TRUE(id.has_value());
    ASSERT_TRUE(pump_until([this] { return !opened.empty() && idle(); }));
    write_file("reload.txt", "new text\n");
    ASSERT_TRUE(tabs->reload(*id, scan_of("new text\n"), "Reloaded for the test"));
    ASSERT_TRUE(pump_until([this] { return events.back() == "message:Reloaded for the test"; }));
    pump_for(100);
    EXPECT_EQ(opened, (std::vector<DocumentId>{*id}));
}

TEST_F(TabsOpenedTest, NotOpenedForAnUntitledOrARecoveredDocument) {
    tabs->add_untitled();
    DocumentTabs::Recovered recovered;
    recovered.path = write_file("kept.txt", "on disk\n");
    recovered.text = "from the copy\n";
    tabs->add_recovered(recovered);
    pump_for(200);
    EXPECT_TRUE(opened.empty());
    EXPECT_EQ(list.records().size(), 2u);
}

TEST_F(TabsOpenedTest, EachFileIsOpenedOnce) {
    const std::string one = write_file("one.txt", "1\n");
    const std::string two = write_file("two.txt", "2\n");
    const std::optional<DocumentId> first = tabs->add_file(one, "one.txt", scan_of("1\n"));
    const std::optional<DocumentId> second = tabs->add_file(two, "two.txt", scan_of("2\n"));
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(second.has_value());
    ASSERT_TRUE(pump_until([this] { return opened.size() == 2u && idle(); }));
    pump_for(100);
    ASSERT_EQ(opened.size(), 2u);
    EXPECT_NE(opened[0], opened[1]);
    for (DocumentId id : opened) {
        EXPECT_TRUE(id == *first || id == *second);
    }
}

TEST_F(TabsOpenedTest, AFirstLoadKeepsItsTimes) {
    const std::string path = write_file("timed.txt", "one\ntwo\n");
    const gint64 before = g_get_monotonic_time();
    const std::optional<DocumentId> id = tabs->add_file(path, "timed.txt", scan_of("one\ntwo\n"));
    ASSERT_TRUE(id.has_value());
    ASSERT_TRUE(pump_until([this] { return !opened.empty() && idle(); }));
    const gint64 after = g_get_monotonic_time();
    const LoadTimes times = tabs->editor(*id)->load_times();
    EXPECT_GE(times.started_us, before);
    EXPECT_GT(times.read_us, 0);
    EXPECT_GT(times.language_us, 0);
    // The read ends before the language is set, and both end before `after`.
    EXPECT_LE(times.started_us + times.read_us + times.language_us, after);
}

TEST_F(TabsOpenedTest, ReopenAsStartsTheTimesAgain) {
    const std::string path = write_file("retimed.txt", "again\n");
    const std::optional<DocumentId> id = tabs->add_file(path, "retimed.txt", scan_of("again\n"));
    ASSERT_TRUE(id.has_value());
    ASSERT_TRUE(pump_until([this] { return !opened.empty() && idle(); }));
    const LoadTimes first = tabs->editor(*id)->load_times();
    tabs->reopen(*id, TextEncoding::Latin1);
    const LoadTimes during = tabs->editor(*id)->load_times();
    EXPECT_GT(during.started_us, first.started_us + first.read_us + first.language_us);
    EXPECT_EQ(during.read_us, 0);
    EXPECT_EQ(during.language_us, 0);
    ASSERT_TRUE(pump_until([this] { return idle(); }));
    const LoadTimes again = tabs->editor(*id)->load_times();
    EXPECT_EQ(again.started_us, during.started_us);
    EXPECT_GT(again.read_us, 0);
    EXPECT_GT(again.language_us, 0);
}

TEST_F(TabsOpenedTest, AnUntitledPageHasNoTimes) {
    tabs->add_untitled();
    ASSERT_EQ(list.records().size(), 1u);
    const LoadTimes times = tabs->editor(list.records().front().id)->load_times();
    EXPECT_EQ(times.started_us, 0);
    EXPECT_EQ(times.read_us, 0);
    EXPECT_EQ(times.language_us, 0);
}

TEST_F(TabsOpenedTest, AnEmptyOpenedCallbackIsAllowed) {
    tabs.reset();
    tabs = std::make_unique<DocumentTabs>(list, callbacks(false));
    const std::string path = write_file("quiet.txt", "quiet\n");
    ASSERT_TRUE(tabs->add_file(path, "quiet.txt", scan_of("quiet\n")).has_value());
    ASSERT_TRUE(pump_until([this] { return idle() && !events.empty(); }));
    EXPECT_EQ(events.back().rfind("message:Opened ", 0), 0u);
    EXPECT_TRUE(opened.empty());
}

} // namespace
