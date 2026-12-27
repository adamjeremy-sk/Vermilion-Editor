// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of Encoding > Reopen as in FormatCommands on a real display (they skip without one): a
// file over the large-file limit asks the size question first (F12), and the questions come in
// order.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "core/document_list.h"
#include "core/open_messages.h"
#include "core/save_messages.h"
#include "core/text_format.h"
#include "core/text_scan.h"
#include "flow/file_probe.h"
#include "test_resource.h"
#include "ui/document_tabs.h"
#include "ui/format_commands.h"

namespace {

namespace fs = std::filesystem;
using vermilion::DocumentId;
using vermilion::DocumentList;
using vermilion::ScanResult;
using vermilion::TextEncoding;
using vermilion::ui::DocumentTabs;
using vermilion::ui::FormatCommands;

bool g_display = false;

constexpr std::uint64_t kMegabyte = 1048576;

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

// Writes `bytes` to a file in the test's folder and returns its path.
std::string write_file(const std::string& name, const std::string& bytes) {
    const std::string path = (fs::path(test_root()) / name).string();
    std::ofstream out(path, std::ios::binary);
    out << bytes;
    return path;
}

// Lines of plain text, at least `bytes` bytes in all.
std::string text_of_size(std::uint64_t bytes) {
    std::string text;
    while (text.size() < bytes) {
        text += "a line of text\n";
    }
    return text;
}

// What a FileProbe finds in the file at path, as the window gets it before the file opens.
ScanResult probe(const std::string& path) {
    std::optional<ScanResult> found;
    vermilion::FileProbe reading(
        path, vermilion::FileProbe::Callbacks{
                  [](int) {},
                  [&found](const vermilion::FileProbe::Result& result) { found = result.scan; }});
    EXPECT_TRUE(pump_until([&found] { return found.has_value(); }));
    return found.value_or(ScanResult{});
}

// One question put to the asker.
struct Asked {
    std::string message;
    std::vector<std::string> buttons;
    std::function<void(int)> answer;
};

class FormatReopenTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        gchar* made = g_dir_make_tmp("vermilion-format-XXXXXX", nullptr);
        std::unique_ptr<gchar, decltype(&g_free)> folder(made, &g_free);
        if (folder) {
            test_root() = folder.get();
            g_setenv("XDG_CACHE_HOME", test_root().c_str(), TRUE);
        }
        g_display = gtk_init_check();
        if (g_display) {
            test_resource::register_once();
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
        tabs = std::make_unique<DocumentTabs>(
            list,
            DocumentTabs::Callbacks{
                [] {},
                [](DocumentId) {},
                [](const std::string&) {},
                [](const std::string&, const std::string&) {},
                [](DocumentId, vermilion::DocumentSaver::Outcome, const std::string&) {},
                [](DocumentId) {},
                {},
                {},
                {},
                [this](DocumentId id, const ScanResult& scan, std::function<void(bool)> go_on) {
                    formats->may_reopen(id, scan, std::move(go_on));
                }});
        formats = std::make_unique<FormatCommands>(
            nullptr, list, *tabs,
            FormatCommands::Callbacks{[] {}, [](const std::string&) {},
                                      [](DocumentId, std::function<void(bool)>) {}});
        formats->set_large_file_limit(1);
        formats->set_asker([this](const std::string& message, const std::string& /*detail*/,
                                  const std::vector<std::string>& buttons,
                                  std::function<void(int)> answer) {
            asked.push_back({message, buttons, std::move(answer)});
        });
    }

    // Opens the file at path with what a probe finds in it, and waits until its load has ended.
    DocumentId open(const std::string& path) {
        const std::optional<DocumentId> id = tabs->add_file(path, "file.txt", probe(path));
        EXPECT_TRUE(id.has_value());
        EXPECT_TRUE(pump_until([this, id] { return quiet(*id); }));
        return id.value_or(0);
    }

    bool quiet(DocumentId id) const {
        const vermilion::ui::EditorPage* page = tabs->editor(id); // borrowed
        return page != nullptr && !page->busy();
    }

    // Waits until the reopen has read the file and loaded it in `encoding`.
    bool reopened_as(DocumentId id, TextEncoding encoding) {
        return pump_until([this, id, encoding] {
            return quiet(id) && list.find(id)->format.encoding == encoding;
        });
    }

    DocumentList list;
    std::unique_ptr<DocumentTabs> tabs; // after list, which it uses
    std::unique_ptr<FormatCommands> formats;
    std::vector<Asked> asked;
};

// A file over the limit asks the size question, with Reopen Anyway; nothing happens before it.
TEST_F(FormatReopenTest, AFileOverTheLimitAsksTheSizeFirst) {
    const std::string text = text_of_size(kMegabyte + 1000);
    const DocumentId id = open(write_file("big.txt", text));
    formats->reopen_as(id, "windows-1252");
    ASSERT_EQ(asked.size(), 1u);
    EXPECT_EQ(asked[0].message, vermilion::large_file_question("file.txt", text.size()).message);
    EXPECT_EQ(asked[0].buttons, (std::vector<std::string>{"Reopen Anyway", "Cancel"}));
    EXPECT_TRUE(quiet(id));
    asked[0].answer(0);
    EXPECT_TRUE(reopened_as(id, TextEncoding::Windows1252));
}

TEST_F(FormatReopenTest, CancelLeavesTheDocumentAsItIs) {
    const DocumentId id = open(write_file("kept.txt", text_of_size(kMegabyte + 1000)));
    formats->reopen_as(id, "windows-1252");
    ASSERT_EQ(asked.size(), 1u);
    asked[0].answer(1);
    EXPECT_TRUE(quiet(id));
    EXPECT_EQ(list.find(id)->format.encoding, TextEncoding::Utf8);
    EXPECT_EQ(asked.size(), 1u);
}

TEST_F(FormatReopenTest, AFileUnderTheLimitReopensWithoutAQuestion) {
    const DocumentId id = open(write_file("small.txt", "small\n"));
    formats->reopen_as(id, "windows-1252");
    EXPECT_TRUE(asked.empty());
    EXPECT_TRUE(reopened_as(id, TextEncoding::Windows1252));
}

// An edited document is asked about its changes after the size, with the chosen encoding's name.
TEST_F(FormatReopenTest, AnEditedDocumentAsksAboutItsChangesAfterTheSize) {
    const DocumentId id = open(write_file("edited.txt", text_of_size(kMegabyte + 1000)));
    list.set_modified(id, true);
    formats->reopen_as(id, "utf-8-bom");
    ASSERT_EQ(asked.size(), 1u);
    asked[0].answer(0);
    ASSERT_EQ(asked.size(), 2u);
    vermilion::TextFormat chosen;
    chosen.encoding = TextEncoding::Utf8;
    chosen.bom = true;
    EXPECT_EQ(asked[1].message,
              vermilion::reopen_question("file.txt", vermilion::encoding_label(chosen)).message);
    EXPECT_EQ(asked[1].buttons, (std::vector<std::string>{"Save and Reopen",
                                                          "Discard Changes and Reopen", "Cancel"}));
    asked[1].answer(1);
    EXPECT_TRUE(pump_until([this, id] { return quiet(id) && !list.find(id)->modified; }));
}

// GUI-5 of 0.10.0: read as UTF-16 the line breaks are gone, and one line of 100,000 characters
// stays.
TEST_F(FormatReopenTest, ALineThatIsEnormousInTheNewEncodingAsks) {
    formats->set_long_line_limit(50000);
    const std::string text = text_of_size(200000);
    const DocumentId id = open(write_file("lines.txt", text));
    formats->reopen_as(id, "utf-16le");
    ASSERT_TRUE(pump_until([this] { return !asked.empty(); }));
    EXPECT_EQ(asked[0].buttons, (std::vector<std::string>{"Reopen Anyway", "Cancel"}));
    EXPECT_NE(asked[0].message.find("has a line of 100,"), std::string::npos) << asked[0].message;
    EXPECT_TRUE(tabs->editor(id)->busy()) << "nobody edits what may be replaced";
    asked[0].answer(1);
    EXPECT_FALSE(tabs->editor(id)->busy());
    EXPECT_EQ(list.find(id)->format.encoding, TextEncoding::Utf8);
    EXPECT_EQ(tabs->editor(id)->text(), text);
    formats->reopen_as(id, "utf-16le");
    ASSERT_TRUE(pump_until([this] { return asked.size() == 2; }));
    asked[1].answer(0);
    ASSERT_TRUE(pump_until([&] { return !tabs->editor(id)->busy(); }));
    EXPECT_EQ(list.find(id)->format.encoding, TextEncoding::Utf16Le);
}

// FILES-3 of 0.10.0.
TEST_F(FormatReopenTest, WordWrapAsksAboutALineThatTakesLong) {
    std::string line;
    for (int i = 0; i < 20000; ++i) {
        line += "e\u0301";
    }
    const DocumentId id = open(write_file("accents.txt", "short\n" + line + "\n"));
    formats->set_wrap(id, true);
    EXPECT_TRUE(asked.empty());
    EXPECT_TRUE(tabs->editor(id)->wraps());
    formats->set_wrap(id, false);
    formats->set_long_line_limit(60000);
    formats->set_wrap(id, true);
    ASSERT_EQ(asked.size(), 1U);
    EXPECT_EQ(asked[0].buttons, (std::vector<std::string>{"Wrap Anyway", "Cancel"}));
    EXPECT_FALSE(tabs->editor(id)->wraps());
    asked[0].answer(1);
    EXPECT_FALSE(tabs->editor(id)->wraps());
    formats->set_wrap(id, true);
    asked[1].answer(0);
    EXPECT_TRUE(tabs->editor(id)->wraps());
}

} // namespace
