// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for File > Reload from Disk in ExternalChangeController: real files, real inspections and
// scans, a recording fake host.

#include <gtest/gtest.h>

#include <gio/gio.h>
#include <glib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/document_list.h"
#include "core/external_change.h"
#include "core/external_messages.h"
#include "core/file_hash.h"
#include "core/open_messages.h"
#include "core/text_format.h"
#include "flow/external_change_controller.h"
#include "flow/glib_timer.h"

namespace {

namespace fs = std::filesystem;

using vermilion::Baseline;
using vermilion::DocumentId;
using vermilion::DocumentList;
using vermilion::ExternalChangeController;
using vermilion::ExternalChangeHost;
using vermilion::FileStamp;
using vermilion::GlibTimer;
using vermilion::OpenWarning;
using vermilion::ReloadAsk;
using vermilion::ScanResult;
using vermilion::TextEncoding;
using vermilion::TextFormat;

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

class TempDir {
public:
    TempDir() {
        char pattern[] = "/tmp/vermilion-reload-XXXXXX";
        const char* made = mkdtemp(pattern);
        dir_ = made != nullptr ? made : "";
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }
    std::string path(const std::string& name) const { return dir_ + "/" + name; }

private:
    std::string dir_;
};

void write_file(const std::string& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
}

// A text file just over the large-file limit.
std::string large_text() {
    std::string text;
    const std::string line = "abcd\n";
    text.reserve(vermilion::kLargeFileBytes + line.size());
    while (text.size() <= vermilion::kLargeFileBytes) {
        text += line;
    }
    return text;
}

FileStamp stamp_of(const std::string& path) {
    FileStamp stamp;
    GFile* file = g_file_new_for_path(path.c_str());
    GFileInfo* info =
        g_file_query_info(file,
                          G_FILE_ATTRIBUTE_STANDARD_SIZE "," G_FILE_ATTRIBUTE_TIME_MODIFIED
                                                         "," G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC,
                          G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
    if (info != nullptr) {
        stamp.size = g_file_info_get_size(info);
        GDateTime* time = g_file_info_get_modification_date_time(info);
        stamp.mtime_us = g_date_time_to_unix_usec(time);
        g_date_time_unref(time);
        g_object_unref(info);
    }
    g_object_unref(file);
    vermilion::Result<vermilion::FileHash> hashed = vermilion::hash_file_blocking(path);
    if (hashed.is_ok()) {
        stamp.hash = hashed.value().hash;
    }
    return stamp;
}

struct Reload {
    DocumentId id = 0;
    std::string message;
    ScanResult scan;
};

struct Question {
    std::string message;
    std::string detail;
    std::string go_label;
    bool offer_dont_ask = false;
    std::function<void(bool)> go;
};

struct OpenAsk {
    std::string message;
    std::string detail;
    std::function<void()> go;
};

// A host that records what the controller asks of it.
class ReloadHost : public ExternalChangeHost {
public:
    std::optional<PageState> page_state(DocumentId id) const override {
        auto found = pages.find(id);
        if (found == pages.end()) {
            return std::nullopt;
        }
        return found->second;
    }
    void set_baseline(DocumentId, const FileStamp&) override { ++other_calls; }
    void show_banner(DocumentId, vermilion::BannerOffer offer) override {
        ++other_calls;
        banner = std::move(offer);
    }
    void hide_banner(DocumentId) override {}
    bool reload(DocumentId id, const ScanResult& scan, const std::string& text) override {
        reloads.push_back({id, text, scan});
        return true;
    }
    void mark_modified(DocumentId) override { ++other_calls; }
    void deleted_on_disk(DocumentId) override { ++other_calls; }
    void back_on_disk(DocumentId) override { ++other_calls; }
    void show_diff(DocumentId) override { ++other_calls; }
    void ask_reload_anyway(const std::string& text, const std::string& detail,
                           std::function<void()> go) override {
        open_asks.push_back({text, detail, std::move(go)});
    }
    void ask_reload(const std::string& text, const std::string& detail, const std::string& label,
                    bool offer, std::function<void(bool)> go) override {
        questions.push_back({text, detail, label, offer, std::move(go)});
    }
    bool confirm_large_reload() const override { return confirm; }
    void set_confirm_large_reload(bool value) override { settings_set.push_back(value); }
    void message(const std::string& text) override { messages.push_back(text); }

    std::map<DocumentId, PageState> pages;
    std::vector<Reload> reloads;
    std::vector<Question> questions;
    std::vector<OpenAsk> open_asks;
    std::vector<bool> settings_set;
    std::vector<std::string> messages;
    bool confirm = true;
    int other_calls = 0;
    std::optional<vermilion::BannerOffer> banner; // the last one shown
};

class ExternalChangeReloadTest : public ::testing::Test {
protected:
    ExternalChangeReloadTest()
        : controller_(std::make_unique<ExternalChangeController>(
              list_, host_, std::make_unique<GlibTimer>(), 40)) {}

    // A file with `text`, a document for it and a quiet page whose baseline is the file as it is.
    DocumentId open(const std::string& name, const std::string& text) {
        const std::string path = dir_.path(name);
        write_file(path, text);
        DocumentId id = list_.add_file(path, name, TextFormat{}, false);
        ExternalChangeHost::PageState state;
        state.quiet = true;
        state.baseline = Baseline{path, stamp_of(path)};
        host_.pages[id] = state;
        return id;
    }

    // Asks for the reload and waits until the controller has nothing under way: it reloaded, or it
    // showed its question, or it said why not.
    void reload_by_hand(DocumentId id) {
        controller_->reload_from_disk(id);
        ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    }

    // Answers the question that was shown last (the user chose the go button) and waits.
    void answer(bool dont_ask) {
        ASSERT_FALSE(host_.questions.empty());
        host_.questions.back().go(dont_ask);
        ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    }

    // Unsaved text, then other bytes from another program, then the bar's Reload.
    void reload_from_the_bar(DocumentId id, const std::string& bytes) {
        list_.set_modified(id, true);
        write_file(path_of(id), bytes);
        controller_->check(id);
        ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
        ASSERT_TRUE(host_.banner);
        host_.banner->on_primary();
        ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    }

    std::string path_of(DocumentId id) const { return list_.find(id)->path; }

    TempDir dir_;
    DocumentList list_;
    ReloadHost host_;
    std::unique_ptr<ExternalChangeController> controller_;
};

TEST_F(ExternalChangeReloadTest, ACleanFileReloadsAtOnceEvenWhenItDidNotChange) {
    DocumentId id = open("a.txt", "one\n");
    reload_by_hand(id);
    ASSERT_EQ(host_.reloads.size(), 1u);
    EXPECT_EQ(host_.reloads[0].id, id);
    EXPECT_EQ(host_.reloads[0].message, vermilion::reloaded_by_hand_message("a.txt"));
    EXPECT_EQ(host_.reloads[0].scan.size, 4u);
    EXPECT_TRUE(host_.questions.empty());
    EXPECT_TRUE(host_.messages.empty());
}

TEST_F(ExternalChangeReloadTest, TheReloadReadsTheNewContent) {
    DocumentId id = open("a.txt", "one\n");
    write_file(path_of(id), "one\ntwo\n");
    reload_by_hand(id);
    ASSERT_EQ(host_.reloads.size(), 1u);
    EXPECT_EQ(host_.reloads[0].scan.size, 8u);
}

TEST_F(ExternalChangeReloadTest, APageWithoutABaselineStillReloads) {
    DocumentId id = open("a.txt", "one\n");
    host_.pages[id].baseline.reset();
    reload_by_hand(id);
    EXPECT_EQ(host_.reloads.size(), 1u);
}

TEST_F(ExternalChangeReloadTest, AnEditedDocumentAsksToDiscardFirst) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_modified(id, true);
    reload_by_hand(id);
    ASSERT_EQ(host_.questions.size(), 1u);
    const vermilion::ReloadQuestion expected =
        vermilion::reload_question("a.txt", ReloadAsk::DiscardChanges, 4);
    EXPECT_EQ(host_.questions[0].message, expected.message);
    EXPECT_EQ(host_.questions[0].detail, expected.detail);
    EXPECT_EQ(host_.questions[0].go_label, expected.go);
    EXPECT_FALSE(host_.questions[0].offer_dont_ask);
    EXPECT_TRUE(host_.reloads.empty());
    answer(false);
    ASSERT_EQ(host_.reloads.size(), 1u);
    EXPECT_EQ(host_.reloads[0].message, vermilion::reloaded_by_hand_message("a.txt"));
    EXPECT_TRUE(host_.settings_set.empty());
}

TEST_F(ExternalChangeReloadTest, CancellingTheQuestionLeavesEverythingAlone) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_modified(id, true);
    reload_by_hand(id);
    ASSERT_EQ(host_.questions.size(), 1u);
    EXPECT_TRUE(list_.held(id));
    pump_for(50);
    EXPECT_TRUE(host_.reloads.empty());
    EXPECT_FALSE(controller_->busy());
    host_.questions[0].go = nullptr; // dismissed
    EXPECT_FALSE(list_.held(id));
    reload_by_hand(id);
    EXPECT_EQ(host_.questions.size(), 2u);
}

TEST_F(ExternalChangeReloadTest, ATickOnTheDiscardQuestionDoesNotChangeTheSetting) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_modified(id, true);
    reload_by_hand(id);
    answer(true);
    EXPECT_EQ(host_.reloads.size(), 1u);
    EXPECT_TRUE(host_.settings_set.empty());
}

TEST_F(ExternalChangeReloadTest, ALargeCleanFileAsksWithTheCheckBox) {
    DocumentId id = open("big.txt", large_text());
    reload_by_hand(id);
    ASSERT_EQ(host_.questions.size(), 1u);
    EXPECT_EQ(host_.questions[0].message,
              vermilion::reload_question("big.txt", ReloadAsk::LargeFile, 0).message);
    EXPECT_TRUE(host_.questions[0].offer_dont_ask);
    EXPECT_EQ(host_.questions[0].go_label, std::string("Reload"));
    EXPECT_TRUE(host_.reloads.empty());
    answer(false);
    EXPECT_EQ(host_.reloads.size(), 1u);
    EXPECT_TRUE(host_.settings_set.empty());
}

TEST_F(ExternalChangeReloadTest, TickingTheBoxTurnsTheSettingOffAndReloads) {
    DocumentId id = open("big.txt", large_text());
    reload_by_hand(id);
    answer(true);
    EXPECT_EQ(host_.settings_set, std::vector<bool>{false});
    EXPECT_EQ(host_.reloads.size(), 1u);
}

TEST_F(ExternalChangeReloadTest, ALargeCleanFileReloadsAtOnceWhenTheSettingIsOff) {
    host_.confirm = false;
    DocumentId id = open("big.txt", large_text());
    reload_by_hand(id);
    EXPECT_TRUE(host_.questions.empty());
    EXPECT_EQ(host_.reloads.size(), 1u);
}

TEST_F(ExternalChangeReloadTest, ALargeEditedFileGetsTheDiscardQuestionWithoutTheBox) {
    DocumentId id = open("big.txt", large_text());
    list_.set_modified(id, true);
    reload_by_hand(id);
    ASSERT_EQ(host_.questions.size(), 1u);
    EXPECT_EQ(host_.questions[0].go_label, std::string("Discard and Reload"));
    EXPECT_FALSE(host_.questions[0].offer_dont_ask);
}

TEST_F(ExternalChangeReloadTest, AMissingFileSaysSoAndNothingElseHappens) {
    DocumentId id = open("a.txt", "one\n");
    fs::remove(path_of(id));
    reload_by_hand(id);
    ASSERT_EQ(host_.messages.size(), 1u);
    EXPECT_EQ(host_.messages[0], vermilion::reload_missing_message("a.txt"));
    EXPECT_TRUE(host_.reloads.empty());
    EXPECT_TRUE(host_.questions.empty());
    EXPECT_FALSE(list_.find(id)->deleted_on_disk);
    EXPECT_EQ(host_.other_calls, 0);
}

TEST_F(ExternalChangeReloadTest, AnUnknownDocumentAndAnUntitledOneDoNothing) {
    controller_->reload_from_disk(99);
    DocumentId untitled = list_.add_untitled();
    ExternalChangeHost::PageState state;
    state.quiet = true;
    host_.pages[untitled] = state;
    controller_->reload_from_disk(untitled);
    EXPECT_FALSE(controller_->busy());
    EXPECT_TRUE(host_.messages.empty());
    EXPECT_TRUE(host_.reloads.empty());
}

TEST_F(ExternalChangeReloadTest, ABusyPageSaysSo) {
    DocumentId id = open("a.txt", "one\n");
    host_.pages[id].quiet = false;
    controller_->reload_from_disk(id);
    EXPECT_FALSE(controller_->busy());
    ASSERT_EQ(host_.messages.size(), 1u);
    EXPECT_EQ(host_.messages[0], vermilion::reload_busy_message("a.txt"));
    EXPECT_TRUE(host_.reloads.empty());
}

TEST_F(ExternalChangeReloadTest, ASecondRequestWhileOneIsUnderWaySaysSo) {
    DocumentId id = open("a.txt", "one\n");
    controller_->reload_from_disk(id);
    controller_->reload_from_disk(id);
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    pump_for(50);
    EXPECT_EQ(host_.reloads.size(), 1u);
    ASSERT_EQ(host_.messages.size(), 1u);
    EXPECT_EQ(host_.messages[0], vermilion::reload_busy_message("a.txt"));
}

// Another program keeps writing to the file, so that a look at it is under way when the person
// answers (LB-81).
TEST_F(ExternalChangeReloadTest, AnAnswerDuringALookIsNotLost) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_modified(id, true);
    reload_by_hand(id);
    ASSERT_EQ(host_.questions.size(), 1u);
    write_file(path_of(id), "one\ntwo\n");
    controller_->check(id);
    ASSERT_TRUE(controller_->busy());
    host_.questions[0].go(false);
    controller_->check(id); // asked for once more: it stands back
    EXPECT_TRUE(host_.reloads.empty());
    ASSERT_TRUE(pump_until([this] { return !host_.reloads.empty(); }));
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    pump_for(50);
    EXPECT_EQ(host_.reloads.size(), 1u);
    EXPECT_EQ(host_.reloads[0].message, vermilion::reloaded_by_hand_message("a.txt"));
    EXPECT_TRUE(host_.messages.empty()); // nothing about "busy"
}

// The person has gone on since, and may have typed.
TEST_F(ExternalChangeReloadTest, AnAnswerThatWaitedTooLongIsGivenUp) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_modified(id, true);
    controller_->set_answer_limit(0);
    reload_by_hand(id);
    ASSERT_EQ(host_.questions.size(), 1u);
    controller_->check(id);
    host_.questions[0].go(false);
    ASSERT_TRUE(pump_until([this] { return !host_.messages.empty(); }));
    pump_for(50);
    EXPECT_EQ(host_.messages[0], vermilion::reload_busy_message("a.txt"));
    EXPECT_TRUE(host_.reloads.empty());
    EXPECT_FALSE(controller_->busy());
}

TEST_F(ExternalChangeReloadTest, AFileWithANulAsksTheOpenQuestionAgainThenReloads) {
    DocumentId id = open("a.txt", "one\n");
    write_file(path_of(id), std::string("ab\0cd\n", 6));
    reload_by_hand(id);
    ASSERT_EQ(host_.open_asks.size(), 1u);
    EXPECT_EQ(host_.open_asks[0].message,
              vermilion::open_question("a.txt", OpenWarning::Binary, 0).message);
    EXPECT_TRUE(host_.reloads.empty());
    host_.open_asks[0].go();
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    ASSERT_EQ(host_.reloads.size(), 1u);
    EXPECT_TRUE(host_.reloads[0].scan.binary);
    EXPECT_EQ(host_.reloads[0].message, vermilion::reloaded_by_hand_message("a.txt"));
}

TEST_F(ExternalChangeReloadTest, AnOtherEncodingIsAnnouncedInTheLineOfTheReload) {
    DocumentId id = open("a.txt", "one\n");
    write_file(path_of(id), "caf\xE9\n");
    reload_by_hand(id);
    ASSERT_EQ(host_.reloads.size(), 1u);
    EXPECT_EQ(host_.reloads[0].message,
              vermilion::reloaded_by_hand_encoding_message("a.txt", "Windows-1252"));
}

TEST_F(ExternalChangeReloadTest, TheNextCheckOfTheFileUsesTheUsualWording) {
    DocumentId id = open("a.txt", "one\n");
    reload_by_hand(id);
    write_file(path_of(id), "one\ntwo\n");
    controller_->check(id);
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    ASSERT_EQ(host_.reloads.size(), 2u);
    EXPECT_EQ(host_.reloads[1].message, vermilion::reloaded_message("a.txt"));
}

TEST_F(ExternalChangeReloadTest, AnAnswerAfterTheControllerIsGoneIsIgnored) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_modified(id, true);
    reload_by_hand(id);
    ASSERT_EQ(host_.questions.size(), 1u);
    std::function<void(bool)> go = host_.questions[0].go;
    host_.questions.clear();
    controller_.reset();
    go(true);
    EXPECT_TRUE(host_.reloads.empty());
    EXPECT_TRUE(host_.settings_set.empty());
}

TEST_F(ExternalChangeReloadTest, ASaveAsWhileTheFileIsLookedAtEndsTheReload) {
    DocumentId id = open("a.txt", "one\n");
    controller_->reload_from_disk(id);
    list_.set_path(id, dir_.path("b.txt"), "b.txt");
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    pump_for(50);
    EXPECT_TRUE(host_.reloads.empty());
    EXPECT_TRUE(host_.questions.empty());
    EXPECT_TRUE(host_.messages.empty());
}

TEST_F(ExternalChangeReloadTest, AFileThatCannotBeReadSaysSoAndTheNextReloadWorks) {
    if (geteuid() == 0) {
        return; // the superuser reads any file
    }
    DocumentId id = open("a.txt", "one\n");
    ASSERT_EQ(chmod(path_of(id).c_str(), 0), 0);
    reload_by_hand(id);
    ASSERT_EQ(host_.messages.size(), 1u);
    EXPECT_EQ(host_.messages[0], vermilion::reload_failed_message("a.txt"));
    EXPECT_TRUE(host_.reloads.empty());
    ASSERT_EQ(chmod(path_of(id).c_str(), 0644), 0);
    reload_by_hand(id);
    EXPECT_EQ(host_.reloads.size(), 1u);
}

TEST_F(ExternalChangeReloadTest, AnAnswerWhileThePageIsBusyOnlySaysSo) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_modified(id, true);
    reload_by_hand(id);
    ASSERT_EQ(host_.questions.size(), 1u);
    host_.pages[id].quiet = false;
    answer(false);
    EXPECT_TRUE(host_.reloads.empty());
    ASSERT_EQ(host_.messages.size(), 1u);
    EXPECT_EQ(host_.messages[0], vermilion::reload_busy_message("a.txt"));
    EXPECT_FALSE(controller_->busy());
}

TEST_F(ExternalChangeReloadTest, APathThroughAFileIsNoFile) {
    write_file(dir_.path("blocker"), "a plain file where a folder should be");
    DocumentId id = list_.add_file(dir_.path("blocker/a.txt"), "a.txt", TextFormat{}, false);
    ExternalChangeHost::PageState state;
    state.quiet = true;
    host_.pages[id] = state;
    reload_by_hand(id);
    ASSERT_EQ(host_.messages.size(), 1u);
    EXPECT_EQ(host_.messages[0], vermilion::reload_missing_message("a.txt"));
    EXPECT_TRUE(host_.reloads.empty());
    EXPECT_TRUE(host_.questions.empty());
}

// What is typed after the answer was not part of it: a reload that comes later asks about it, also
// while the file is still read.
TEST_F(ExternalChangeReloadTest, WhatIsTypedAfterTheAnswerIsAskedAbout) {
    DocumentId id = open("a.bin", std::string("a\0b", 3));
    reload_by_hand(id);
    ASSERT_EQ(host_.open_asks.size(), 1U);
    controller_->check(id); // a look is under way when the answer comes
    host_.open_asks[0].go();
    host_.pages[id].edits += 1;
    list_.set_modified(id, true);
    ASSERT_TRUE(pump_until([this] { return !host_.questions.empty(); }));
    EXPECT_TRUE(host_.reloads.empty());
    EXPECT_EQ(host_.questions[0].message,
              vermilion::reload_question("a.bin", vermilion::ReloadAsk::DiscardChanges, 3).message);
}

TEST_F(ExternalChangeReloadTest, WhatIsTypedWhileTheFileIsReadIsAskedAbout) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_modified(id, true);
    reload_by_hand(id);
    ASSERT_EQ(host_.questions.size(), 1U);
    host_.questions[0].go(false); // the reading begins
    host_.pages[id].edits += 1;
    ASSERT_TRUE(pump_until([this] { return host_.questions.size() == 2U; }));
    EXPECT_TRUE(host_.reloads.empty());
    answer(false);
    EXPECT_EQ(host_.reloads.size(), 1U);
}

// A document that was opened as UTF-16 by choice: its lines are weighed as they are in that. With
// Word Wrap on, the weight that they have then counts.
TEST_F(ExternalChangeReloadTest, TheLinesAreWeighedAsTheDocumentShowsThem) {
    std::string wide;
    for (int i = 0; i < 40000; ++i) {
        wide += std::string("\t\0", 2);
    }
    DocumentId id = open("tabs.txt", wide);
    vermilion::TextFormat format;
    format.encoding = vermilion::TextEncoding::Utf16Le;
    list_.set_format(id, format, false);
    list_.set_encoding_chosen(id, true);
    reload_by_hand(id);
    ASSERT_EQ(host_.open_asks.size(), 1U);
    EXPECT_NE(host_.open_asks[0].message.find("takes long to display"), std::string::npos);
    std::string accents;
    for (int i = 0; i < 90000; ++i) {
        accents += "e\u0301";
    }
    DocumentId wrapped = open("accents.txt", accents);
    reload_by_hand(wrapped);
    EXPECT_EQ(host_.reloads.size(), 1U);
    host_.pages[wrapped].wrapped = true;
    reload_by_hand(wrapped);
    EXPECT_EQ(host_.reloads.size(), 1U);
    EXPECT_EQ(host_.open_asks.size(), 2U);
}

// The history begins anew with bytes that are no text, so one click took the unsaved text for good.
TEST_F(ExternalChangeReloadTest, UnsavedTextThatNoUndoReturnsIsAskedAbout) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_encoding_chosen(id, true); // UTF-8
    reload_from_the_bar(id, "th\xE9irs\n");
    EXPECT_TRUE(host_.reloads.empty());
    ASSERT_EQ(host_.questions.size(), 1u);
    const vermilion::ReloadQuestion expected = vermilion::not_text_question("a.txt");
    EXPECT_EQ(host_.questions[0].message, expected.message);
    EXPECT_EQ(host_.questions[0].detail, expected.detail);
    EXPECT_EQ(host_.questions[0].go_label, expected.go);
    EXPECT_NE(expected.detail.find(vermilion::changes_lost_for_good("a.txt")), std::string::npos);
    answer(false);
    EXPECT_EQ(host_.reloads.size(), 1u);
}

TEST_F(ExternalChangeReloadTest, UnsavedTextThatAnUndoReturnsIsNot) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_encoding_chosen(id, true);
    reload_from_the_bar(id, "th\xC3\xA9irs\n");
    EXPECT_EQ(host_.reloads.size(), 1u);
    DocumentId found = open("b.txt", "one\n"); // its encoding is found anew: every byte fits
    reload_from_the_bar(found, "th\xE9irs\n");
    EXPECT_EQ(host_.reloads.size(), 2u);
    EXPECT_TRUE(host_.questions.empty());
    EXPECT_TRUE(host_.open_asks.empty());
}

TEST_F(ExternalChangeReloadTest, TheQuestionAboutABinaryFileTellsOfTheUnsavedText) {
    DocumentId id = open("a.txt", "one\n");
    const std::string nul("ab\0cd\n", 6);
    reload_from_the_bar(id, nul);
    EXPECT_TRUE(host_.questions.empty());
    ASSERT_EQ(host_.open_asks.size(), 1u);
    EXPECT_NE(host_.open_asks[0].detail.find(vermilion::changes_lost_for_good("a.txt")),
              std::string::npos);
    // File > Reload from Disk has asked about the changes before it reads the file.
    host_.open_asks[0].go = nullptr;
    reload_by_hand(id);
    answer(false);
    ASSERT_EQ(host_.open_asks.size(), 2u);
    EXPECT_EQ(host_.open_asks[1].detail,
              vermilion::open_question("a.txt", OpenWarning::Binary, 0).detail);
}

// The answer is about the text that the question came for.
TEST_F(ExternalChangeReloadTest, AnAnswerForAnotherTextBeginsAnew) {
    DocumentId id = open("a.txt", "one\n");
    reload_from_the_bar(id, std::string("ab\0cd\n", 6));
    ASSERT_EQ(host_.open_asks.size(), 1u);
    ++host_.pages[id].edits;
    host_.open_asks[0].go();
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    EXPECT_TRUE(host_.reloads.empty());
    EXPECT_EQ(host_.questions.size(), 1u); // "Discard your changes?"
}

// The text of a file that was gone is nowhere else, though nobody has changed it.
TEST_F(ExternalChangeReloadTest, AFileThatComesBackAsNoTextIsNotTakenUnasked) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_encoding_chosen(id, true);
    fs::remove(path_of(id));
    controller_->check(id);
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    ASSERT_TRUE(list_.find(id)->deleted_on_disk);
    write_file(path_of(id), "th\xE9irs\n");
    controller_->check(id);
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    EXPECT_TRUE(host_.reloads.empty());
    ASSERT_TRUE(host_.banner);
    host_.banner->on_primary();
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    EXPECT_EQ(host_.questions.size(), 1u);
}

// Its text and all that an Undo leads back to would go, without a word.
TEST_F(ExternalChangeReloadTest, ATextWhoseFileIsNoneAnyLongerIsNotReloadedByItself) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_encoding_chosen(id, true);
    write_file(path_of(id), "th\xE9irs\n");
    controller_->check(id);
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    EXPECT_TRUE(host_.reloads.empty());
    ASSERT_TRUE(host_.banner);
    EXPECT_EQ(host_.banner->text, vermilion::banner_text(vermilion::BannerKind::Changed, "a.txt"));
    host_.banner->on_primary(); // nothing is unsaved, so nothing is asked
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    EXPECT_EQ(host_.reloads.size(), 1u);
    EXPECT_TRUE(host_.questions.empty());
}

TEST_F(ExternalChangeReloadTest, ADocumentThatShowsNoTextGoesOnFollowingItsFile) {
    DocumentId id = open("a.txt", "th\xE9irs\n");
    list_.set_encoding_chosen(id, true);
    list_.set_read_only(id, true);
    write_file(path_of(id), "th\xE9irs\nand more\xE9\n");
    controller_->check(id);
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    EXPECT_EQ(host_.reloads.size(), 1u);
    EXPECT_FALSE(host_.banner);
}

// The bar's Reload was reading a slow disk when a question about the text came up: the text went
// under it, and the answer saved the file's own.
TEST_F(ExternalChangeReloadTest, AReloadWaitsForTheAnswerOfAQuestion) {
    DocumentId id = open("a.txt", "one\n");
    vermilion::DocumentList::Hold hold = list_.hold(id, DocumentList::HoldFor::Question);
    reload_from_the_bar(id, "theirs\n");
    EXPECT_TRUE(host_.reloads.empty());
    write_file(path_of(id), "theirs, later\n");
    hold.reset();
    controller_->settled(id);
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    ASSERT_EQ(host_.reloads.size(), 1u);
    EXPECT_EQ(*host_.reloads[0].scan.bytes, "theirs, later\n");
}

TEST_F(ExternalChangeReloadTest, ASaveSinceEndsTheWishForAReload) {
    DocumentId id = open("a.txt", "one\n");
    vermilion::DocumentList::Hold hold = list_.hold(id, DocumentList::HoldFor::Question);
    reload_from_the_bar(id, "theirs\n");
    host_.banner.reset();
    list_.want_save(id); // the answer was a save, which then was given up
    hold.reset();
    controller_->settled(id);
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    EXPECT_TRUE(host_.reloads.empty());
    EXPECT_TRUE(host_.banner) << "there still is something to tell";
}

// The same without a question open by the time that the file is read.
TEST_F(ExternalChangeReloadTest, ASaveWhileTheFileIsReadEndsTheReload) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_modified(id, true);
    write_file(path_of(id), "theirs\n");
    reload_by_hand(id);
    ASSERT_EQ(host_.questions.size(), 1u);
    host_.questions[0].go(false);
    list_.want_save(id);
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    EXPECT_TRUE(host_.reloads.empty());
    EXPECT_TRUE(host_.banner);
}

// Its text is in no file, though nobody has changed it.
TEST_F(ExternalChangeReloadTest, ReloadFromDiskAsksAboutATextWhoseFileWasGone) {
    DocumentId id = open("a.txt", "one\n");
    list_.set_deleted_on_disk(id, true);
    write_file(path_of(id), std::string("a\0b\n", 4));
    reload_by_hand(id);
    ASSERT_EQ(host_.questions.size(), 1u);
    EXPECT_NE(host_.questions[0].detail.find("will be lost"), std::string::npos);
    EXPECT_TRUE(host_.open_asks.empty());
}

TEST_F(ExternalChangeReloadTest, ReloadAnywayTakesTheFileAsItIsThen) {
    DocumentId id = open("a.txt", "one\n");
    reload_from_the_bar(id, std::string("ab\0cd\n", 6));
    ASSERT_EQ(host_.open_asks.size(), 1u);
    write_file(path_of(id), std::string("another \0 one\n", 14));
    host_.open_asks[0].go(); // about a version that is there no more
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    EXPECT_TRUE(host_.reloads.empty());
    ASSERT_EQ(host_.open_asks.size(), 2u);
    write_file(path_of(id), "text again\n");
    host_.open_asks[1].go();
    ASSERT_TRUE(pump_until([this] { return !controller_->busy(); }));
    ASSERT_EQ(host_.reloads.size(), 1u);
    EXPECT_EQ(*host_.reloads[0].scan.bytes, "text again\n");
}

// The tab is there before its text: a look asked for then was forgotten, and with it what had been
// written while the file was read.
TEST_F(ExternalChangeReloadTest, ALookBeforeTheLoadHasEndedIsDoneAfterIt) {
    DocumentId id = open("a.txt", "one\n");
    const std::optional<Baseline> read = host_.pages[id].baseline;
    host_.pages[id].baseline.reset();
    controller_->follow_active(); // the switch to the new tab
    write_file(path_of(id), "one\ntwo\n");
    EXPECT_FALSE(controller_->busy());
    host_.pages[id].baseline = read;
    controller_->settled(id);
    ASSERT_TRUE(pump_until([this] { return host_.reloads.size() == 1; }));
}

} // namespace
