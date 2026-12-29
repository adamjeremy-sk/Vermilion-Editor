// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests what a page's edits, loads and saves mean for the list, crash recovery and the window: all
// three write down what they are told, in one list, so that the order is tested too. No display.

#include "flow/document_events.h"

#include <glib.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "core/baseline.h"
#include "core/document_list.h"
#include "core/text_scan.h"
#include "flow/document_observer.h"

namespace {

using vermilion::Baseline;
using vermilion::DocumentEvents;
using vermilion::DocumentId;
using vermilion::DocumentList;
using vermilion::DocumentObserver;
using vermilion::DocumentPages;
using vermilion::FilePlace;
using vermilion::ReadBack;
using vermilion::ScanResult;
using vermilion::TextEncoding;
using vermilion::TextFormat;
using Did = std::vector<std::string>;
using Outcome = vermilion::DocumentSaver::Outcome;

class FakePages : public DocumentPages {
public:
    struct State {
        Page page;
        std::optional<Baseline> baseline;
        FilePlace place;
        Loaded loaded;
        bool locked = false;
    };

    explicit FakePages(Did& did) : did_(did) {}

    std::optional<Page> page(DocumentId id) const override {
        const auto found = states.find(id);
        return found != states.end() ? std::optional<Page>(found->second.page) : std::nullopt;
    }
    std::optional<Baseline> baseline(DocumentId id) const override {
        return states.at(id).baseline;
    }
    FilePlace place(DocumentId id) const override { return states.at(id).place; }
    Loaded loaded(DocumentId id) const override { return states.at(id).loaded; }
    void load(DocumentId /*id*/, const std::string& /*path*/, TextEncoding encoding,
              const ScanResult& /*scan*/, bool at_once) override {
        did_.push_back(at_once ? "load at once" : "load");
        encoding_loaded = encoding;
    }
    void finish_load(DocumentId /*id*/, const std::string& /*path*/, bool read_only) override {
        did_.emplace_back(read_only ? "finish, read-only" : "finish");
    }
    void set_locked(DocumentId id, bool locked) override {
        states.at(id).page.busy = locked;
        did_.emplace_back(locked ? "lock" : "unlock");
    }
    void mark_modified(DocumentId /*id*/) override { did_.emplace_back("mark"); }
    void note_file_mode(DocumentId id, unsigned mode) override {
        states.at(id).place.mode = static_cast<mode_t>(mode);
    }
    void keep_view(DocumentId /*id*/) override { did_.emplace_back("keep view"); }
    void keep_format(DocumentId /*id*/) override {}
    void restore_view(DocumentId /*id*/) override { did_.emplace_back("restore view"); }
    void refresh_tab(DocumentId /*id*/) override { ++refreshed; }
    int refreshed = 0;

    std::map<DocumentId, State> states;
    std::optional<TextEncoding> encoding_loaded;

private:
    Did& did_;
};

class Recovery : public DocumentObserver {
public:
    explicit Recovery(Did& did) : did_(did) {}
    void document_edited(DocumentId /*id*/, std::uint64_t chars) override {
        did_.push_back("r: edited " + std::to_string(chars));
    }
    void document_modified(DocumentId /*id*/, bool modified) override {
        did_.emplace_back(modified ? "r: modified" : "r: unmodified");
    }
    void document_saved(DocumentId /*id*/) override { did_.emplace_back("r: saved"); }
    void document_reloading(DocumentId /*id*/) override { did_.emplace_back("r: reloading"); }
    void document_synced(DocumentId /*id*/, std::optional<vermilion::CopyVersion> time) override {
        did_.push_back("r: synced " +
                       (time ? std::to_string(time->mtime_us) : std::string("nothing")));
    }
    void document_deleted_on_disk(DocumentId /*id*/, std::uint64_t /*chars*/) override {
        did_.emplace_back("r: deleted");
    }
    void document_at_risk(DocumentId /*id*/, std::function<void()> go_on) override {
        did_.emplace_back("r: at risk");
        waiting = std::move(go_on);
    }
    void document_place(DocumentId /*id*/, const FilePlace& place) override {
        places.push_back(place);
    }
    std::vector<FilePlace> places;
    std::function<void()> waiting;
    void document_closing(DocumentId /*id*/) override { did_.emplace_back("r: closing"); }

private:
    Did& did_;
};

class DocumentEventsTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::unique_ptr<gchar, decltype(&g_free)> folder(
            g_dir_make_tmp("vermilion-events-XXXXXX", nullptr), &g_free);
        ASSERT_TRUE(folder);
        root_ = folder.get();
        path_ = root_ + "/a.txt";
        std::ofstream(path_) << "text\n";
        events_ = std::make_unique<DocumentEvents>(
            list_, pages_,
            DocumentEvents::Callbacks{
                [] {}, [this](const std::string& text) { said_.push_back(text); },
                [this](const std::string&, const std::string&) { did_.emplace_back("failed"); },
                [this](DocumentId, Outcome, const std::string&) { did_.emplace_back("saved"); },
                [this](DocumentId) { did_.emplace_back("settled"); },
                [this](DocumentId) { did_.emplace_back("opened"); },
                [this](DocumentId) { did_.emplace_back("late"); }});
        events_->set_observer(&recovery_);
        id_ = list_.add_file(path_, "a.txt", TextFormat{}, false);
        pages_.states[id_].page.characters = 5;
        pages_.states[id_].baseline = Baseline{path_, vermilion::FileStamp{7, 5, 1, false}};
    }

    void TearDown() override {
        events_.reset();
        std::error_code error;
        std::filesystem::remove_all(root_, error);
    }

    Did taken() { return std::exchange(did_, Did{}); }

    std::string root_;
    std::string path_;
    Did did_;
    Did said_;
    DocumentList list_;
    FakePages pages_{did_};
    Recovery recovery_{did_};
    std::unique_ptr<DocumentEvents> events_; // after what it uses
    DocumentId id_ = 0;
};

TEST_F(DocumentEventsTest, OnlyTheFirstLoadOpens) {
    events_->expect_first_load(id_);
    events_->on_loaded(id_, true);
    EXPECT_EQ(taken(), (Did{"finish", "opened", "r: synced 7", "settled"}));
    events_->on_loaded(id_, true);
    EXPECT_EQ(taken(), (Did{"finish", "r: synced 7", "settled"}));
}

TEST_F(DocumentEventsTest, BytesThatCannotBeShownMakeItReadOnly) {
    events_->on_loaded(id_, false);
    EXPECT_TRUE(list_.find(id_)->read_only);
    EXPECT_EQ(taken().front(), "finish, read-only");
}

TEST_F(DocumentEventsTest, AGoodSaveEndsTheRecoveryCopyBeforeTheWindowHears) {
    list_.set_deleted_on_disk(id_, true);
    events_->on_saved(id_, Outcome::Saved, std::string());
    EXPECT_EQ(taken(), (Did{"r: saved", "saved", "r: synced 7", "settled"}));
    EXPECT_FALSE(list_.find(id_)->deleted_on_disk);
    list_.set_modified(id_, true); // typed while the file was read back
    events_->on_saved(id_, Outcome::Saved, std::string());
    EXPECT_EQ(taken(), (Did{"r: saved", "r: edited 5", "saved", "r: synced 7", "settled"}));
}

TEST_F(DocumentEventsTest, ASaveThatWentWrongKeepsTheRecoveryCopy) {
    list_.set_deleted_on_disk(id_, true);
    pages_.states[id_].baseline.reset();
    for (const Outcome outcome : {Outcome::Failed, Outcome::Harmed, Outcome::NotReadBack}) {
        events_->on_saved(id_, outcome, "no");
        EXPECT_EQ(taken(), (Did{"saved", "r: synced nothing", "settled"}));
        EXPECT_TRUE(list_.find(id_)->deleted_on_disk);
    }
    events_->on_saved(id_, Outcome::ChangedOnDisk, std::string());
    EXPECT_EQ(taken(), (Did{"saved", "settled"}));
    events_->on_saved(id_, Outcome::NotKept, std::string()); // the file is there, if a wrong one
    EXPECT_FALSE(list_.find(id_)->deleted_on_disk);
    EXPECT_EQ(taken().front(), "saved");
}

TEST_F(DocumentEventsTest, AReloadKeepsTheViewAndSaysItsOwnLine) {
    list_.set_deleted_on_disk(id_, true);
    ASSERT_TRUE(events_->reload(id_, ScanResult{}, "Reloaded."));
    EXPECT_EQ(taken(), (Did{"keep view", "r: reloading", "load at once"}));
    EXPECT_FALSE(list_.find(id_)->deleted_on_disk);
    events_->on_loaded(id_, true);
    EXPECT_EQ(taken(), (Did{"finish", "restore view", "r: synced 7", "settled"}));
    EXPECT_EQ(said_, Did{"Reloaded."});
    pages_.states[id_].page.busy = true;
    EXPECT_FALSE(events_->reload(id_, ScanResult{}, "Reloaded."));
    EXPECT_TRUE(taken().empty());
}

TEST_F(DocumentEventsTest, ReopenAsLocksThePageUntilTheFileIsRead) {
    events_->reopen(id_, TextEncoding::Latin1);
    EXPECT_EQ(taken(), Did{"lock"});
    const gint64 end = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
    while (did_.empty() && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, TRUE);
    }
    EXPECT_EQ(taken(), (Did{"unlock", "r: reloading", "load"}));
    EXPECT_EQ(pages_.encoding_loaded, std::optional<TextEncoding>(TextEncoding::Latin1));
    EXPECT_TRUE(list_.find(id_)->encoding_chosen);
}

// A question about the text came up while the file was read: the text stays until the answer.
TEST_F(DocumentEventsTest, ReopenAsWaitsForTheAnswerOfAQuestion) {
    const auto wait = [this](const std::string& what) {
        const gint64 end = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
        while (std::find(did_.begin(), did_.end(), what) == did_.end() &&
               g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
        return taken();
    };
    DocumentList::Hold hold = list_.hold(id_, DocumentList::HoldFor::Question);
    events_->reopen(id_, TextEncoding::Latin1);
    EXPECT_EQ(wait("unlock"), (Did{"lock", "unlock"}));
    EXPECT_FALSE(list_.find(id_)->encoding_chosen);
    hold.reset();
    events_->released(id_);
    EXPECT_EQ(wait("load"), (Did{"lock", "unlock", "r: reloading", "load"}));
    EXPECT_TRUE(list_.find(id_)->encoding_chosen);
}

// Who saves the text does not want another one in its place any more.
TEST_F(DocumentEventsTest, ASaveEndsAReopenThatStillReads) {
    events_->reopen(id_, TextEncoding::Latin1);
    events_->give_up_reopen(id_);
    EXPECT_EQ(taken(), (Did{"lock", "unlock"}));
    const gint64 end = g_get_monotonic_time() + 100 * 1000;
    while (g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(500);
    }
    EXPECT_TRUE(taken().empty());
    events_->give_up_reopen(id_); // nothing to give up
    EXPECT_TRUE(taken().empty());
}

// Keep mine was still looking at the file when Reopen as began: the text is the person's by the
// time that the file is read.
TEST_F(DocumentEventsTest, ReopenAsDoesNotTakeATextThatIsInNoFileSince) {
    events_->reopen(id_, TextEncoding::Latin1);
    list_.set_modified(id_, true);
    const gint64 end = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
    while (said_.empty() && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(500);
    }
    EXPECT_EQ(taken(), (Did{"lock", "unlock"}));
    EXPECT_EQ(said_, Did{"Could not reopen “a.txt”."});
    EXPECT_TRUE(list_.find(id_)->modified);
}

TEST_F(DocumentEventsTest, ReopenAsOfAFileThatIsGoneChangesNothing) {
    std::filesystem::remove(path_);
    events_->reopen(id_, TextEncoding::Latin1);
    const gint64 end = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
    while (did_.size() < 2 && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, TRUE);
    }
    EXPECT_EQ(taken(), (Did{"lock", "unlock", "failed"}));
    EXPECT_FALSE(list_.find(id_)->encoding_chosen);
}

TEST_F(DocumentEventsTest, AClosedTabHearsNothingMore) {
    events_->reopen(id_, TextEncoding::Latin1);
    events_->closing(id_);
    pages_.states.erase(id_);
    EXPECT_EQ(taken(), (Did{"lock", "r: closing"}));
    const gint64 end = g_get_monotonic_time() + 100 * 1000;
    while (g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(500);
    }
    events_->on_modified(id_, true);
    events_->on_edited(id_);
    events_->on_loaded(id_, true);
    events_->on_read_back_late(id_);
    events_->note_deleted_on_disk(id_);
    EXPECT_TRUE(taken().empty());
}

TEST_F(DocumentEventsTest, ALateAnswerThatNeverCameLeavesTheFileGone) {
    list_.set_deleted_on_disk(id_, true);
    pages_.states[id_].page.read_back = ReadBack::Unreadable;
    events_->on_read_back_late(id_);
    EXPECT_TRUE(list_.find(id_)->deleted_on_disk);
    pages_.states[id_].page.read_back = ReadBack::Same;
    events_->on_read_back_late(id_);
    EXPECT_FALSE(list_.find(id_)->deleted_on_disk);
    EXPECT_EQ(taken().back(), "late");
}

TEST_F(DocumentEventsTest, WithoutRecoveryAWriteInPlaceGoesOn) {
    int went = 0;
    events_->set_observer(nullptr);
    events_->at_risk(id_, [&went] { ++went; });
    EXPECT_EQ(went, 1);
}

TEST_F(DocumentEventsTest, RecoveryHearsOfTheFlagAndOfAFileThatIsGone) {
    events_->on_modified(id_, true);
    EXPECT_TRUE(list_.find(id_)->modified);
    events_->on_modified(id_, false); // an Undo to the text of the file ends the copy
    EXPECT_FALSE(list_.find(id_)->modified);
    EXPECT_EQ(taken(), (Did{"r: modified", "r: unmodified"}));
    EXPECT_EQ(pages_.refreshed, 2);
    events_->note_deleted_on_disk(id_);
    EXPECT_EQ(taken(), Did{"r: deleted"});
    EXPECT_EQ(pages_.refreshed, 3);
    events_->note_back_on_disk(id_);
    EXPECT_TRUE(taken().empty());
    EXPECT_EQ(pages_.refreshed, 4);
}

TEST_F(DocumentEventsTest, AWriteInPlaceWaitsForTheRecoveryCopy) {
    int went = 0;
    events_->at_risk(id_, [&went] { ++went; });
    EXPECT_EQ(went, 0);
    EXPECT_EQ(taken(), Did{"r: at risk"});
    ASSERT_TRUE(recovery_.waiting);
    recovery_.waiting();
    EXPECT_EQ(went, 1);
}

TEST_F(DocumentEventsTest, RecoveryKnowsWhereTheFileIs) {
    pages_.states[id_].place = FilePlace{path_, 0644};
    events_->on_loaded(id_, true);
    ASSERT_EQ(recovery_.places.size(), 1U);
    EXPECT_EQ(recovery_.places[0].target, path_);
    events_->note_file_mode(id_, 0644);
    EXPECT_EQ(recovery_.places.size(), 1U);
    events_->note_file_mode(id_, 0600);
    ASSERT_EQ(recovery_.places.size(), 2U);
    EXPECT_EQ(recovery_.places[1].mode, std::optional<mode_t>(0600));
}

TEST_F(DocumentEventsTest, ALoadGivesTheListTheFormatAndNoChanges) {
    TextFormat chosen;
    chosen.encoding = TextEncoding::Latin1;
    list_.set_format(id_, chosen, false);
    list_.set_modified(id_, true);
    pages_.states[id_].loaded.format.line_ending = vermilion::LineEnding::CrLf;
    pages_.states[id_].loaded.mixed_line_endings = true;
    events_->on_loaded(id_, true);
    const vermilion::DocumentRecord& record = *list_.find(id_);
    EXPECT_FALSE(record.modified);
    EXPECT_TRUE(record.mixed_line_endings);
    EXPECT_EQ(record.format.line_ending, vermilion::LineEnding::CrLf);
    EXPECT_EQ(record.format.encoding, TextEncoding::Latin1);
    EXPECT_EQ(pages_.refreshed, 1);
}

TEST_F(DocumentEventsTest, AReloadOfABinaryFileIsReadOnly) {
    ScanResult binary;
    binary.binary = true;
    ASSERT_TRUE(events_->reload(id_, binary, "Reloaded."));
    EXPECT_TRUE(list_.find(id_)->read_only);
    ASSERT_TRUE(events_->reload(id_, ScanResult{}, "Reloaded."));
    EXPECT_FALSE(list_.find(id_)->read_only);
}

} // namespace
