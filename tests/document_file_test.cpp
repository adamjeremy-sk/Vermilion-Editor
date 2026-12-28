// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests what an open text knows of its file, on real files and with a text that is only a string:
// no window and no display.

#include "flow/document_file.h"

#include <fcntl.h>
#include <sys/stat.h>

#include <glib.h>
#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "core/file_hash.h"
#include "core/saved_check.h"
#include "core/text_codec.h"
#include "core/text_merge.h"
#include "core/text_scan.h"
#include "flow/save_host.h"

namespace {

namespace fs = std::filesystem;
using vermilion::DocumentFile;
using vermilion::DocumentText;
using vermilion::FileStamp;
using vermilion::FileText;
using vermilion::ReadBack;
using vermilion::SavedCheck;
using vermilion::TextFormat;
using Outcome = vermilion::DocumentSaver::Outcome;

class PlainText : public DocumentText {
public:
    vermilion::TextState state() const override { return vermilion::TextState(now); }
    std::uint64_t epoch() const override { return reading; }
    bool modified() const override { return flag; }
    void set_modified(bool modified) override { flag = modified; }

    std::string now;
    std::uint64_t reading = 1;
    bool flag = false;
};

class DocumentFileTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::unique_ptr<gchar, decltype(&g_free)> folder(
            g_dir_make_tmp("vermilion-document-file-XXXXXX", nullptr), &g_free);
        ASSERT_TRUE(folder);
        root_ = folder.get();
        path_ = root_ + "/a.txt";
        file_ = std::make_unique<DocumentFile>(
            text_,
            DocumentFile::Callbacks{
                [] {},
                [this](Outcome outcome, const std::string&) { outcomes_.push_back(outcome); },
                [this](bool flag) { told_.push_back(flag); }, [this] { ++edited_; },
                [this] { ++late_; }, [this] { ++behind_merge_; },
                [](const std::function<void()>& go_on) { go_on(); }});
    }

    void TearDown() override {
        file_.reset();
        std::error_code error;
        fs::remove_all(root_, error);
    }

    static bool pump_until(const std::function<bool()>& done) {
        const gint64 end = g_get_monotonic_time() + 10 * G_USEC_PER_SEC;
        while (!done() && g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
        return done();
    }

    // As typing does it.
    void type(const std::string& now) {
        text_.now = now;
        file_->text_changed();
        const bool before = text_.flag;
        text_.flag = true;
        if (!before) {
            file_->typed_while_saving(true);
        }
    }

    // As an Undo that comes to this text.
    void undo_to(const std::string& now) {
        text_.now = now;
        file_->text_changed();
        file_->undone();
        file_->settle_after_history();
    }

    Outcome save(bool overwrite = false) {
        const std::size_t before = outcomes_.size();
        file_->save(path_, TextFormat{}, overwrite, false);
        EXPECT_TRUE(pump_until([&] { return outcomes_.size() > before; }));
        return outcomes_.back();
    }

    // The file holds `bytes`, which another program wrote, and is read again; the text of before
    // stays behind an Undo.
    void read_again(const std::string& bytes, std::uint64_t epoch, bool whole = true) {
        write(bytes);
        struct stat found {};
        ASSERT_EQ(stat(path_.c_str(), &found), 0);
        vermilion::ScanResult scan;
        scan.bytes = std::make_shared<const std::string>(bytes);
        scan.size = bytes.size();
        scan.hash = vermilion::hash_bytes(bytes.data(), bytes.size());
        scan.mtime_us = found.st_mtim.tv_sec * G_USEC_PER_SEC + found.st_mtim.tv_nsec / 1000;
        file_->begin_load(path_, scan, vermilion::TextEncoding::Utf8, true);
        file_->take_format(vermilion::text_for_editor(scan.bytes, vermilion::TextEncoding::Utf8));
        text_.now = bytes;
        text_.reading = epoch;
        file_->loaded(whole);
        text_.flag = false;
    }

    // An Undo or a Redo that goes to a text of this epoch.
    void go_to(const std::string& now, std::uint64_t epoch) {
        text_.now = now;
        file_->text_changed();
        file_->undone();
        text_.reading = epoch;
        file_->moved_in_history();
        file_->settle_after_history();
    }

    void write(const std::string& bytes) const { std::ofstream(path_, std::ios::binary) << bytes; }
    std::string read() const {
        std::ostringstream all;
        all << std::ifstream(path_, std::ios::binary).rdbuf();
        return all.str();
    }

    std::string root_;
    std::string path_;
    PlainText text_;
    std::unique_ptr<DocumentFile> file_; // after text_, which it uses
    std::vector<Outcome> outcomes_;
    std::vector<bool> told_;
    int edited_ = 0;
    int late_ = 0;
    int behind_merge_ = 0;
};

TEST_F(DocumentFileTest, AGoodSaveKnowsItsFile) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    EXPECT_EQ(read(), "one\n");
    EXPECT_FALSE(text_.flag);
    EXPECT_EQ(told_, std::vector<bool>{false});
    EXPECT_EQ(file_->read_back(), ReadBack::Same);
    ASSERT_TRUE(file_->baseline());
    EXPECT_EQ(file_->baseline()->path, path_);
    ASSERT_TRUE(file_->merge_base().text);
    EXPECT_EQ(*file_->merge_base().text, "one\n");
}

TEST_F(DocumentFileTest, WhatIsTypedDuringASaveIsAnEdit) {
    type("one\n");
    file_->save(path_, TextFormat{}, false, false);
    type("two\n");
    ASSERT_TRUE(pump_until([this] { return !outcomes_.empty(); }));
    EXPECT_EQ(outcomes_.back(), Outcome::Saved);
    EXPECT_EQ(read(), "one\n");
    EXPECT_TRUE(text_.flag);
    undo_to("one\n"); // what the file holds
    EXPECT_FALSE(text_.flag);
}

TEST_F(DocumentFileTest, TheTextDecidesAfterAnUndo) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    undo_to("");
    EXPECT_TRUE(text_.flag);
    undo_to("one\n");
    EXPECT_FALSE(text_.flag);
    file_->format_changed(); // the same text, but the next save writes something else
    undo_to("one\n");
    EXPECT_TRUE(text_.flag);
}

// The file will hold "two", whatever it held when the Undo came.
TEST_F(DocumentFileTest, AnUndoWhileTheFileIsWrittenIsAnEdit) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    type("two\n");
    file_->save(path_, TextFormat{}, false, false);
    undo_to("one\n");
    EXPECT_TRUE(text_.flag);
    ASSERT_TRUE(pump_until([this] { return outcomes_.size() == 2; }));
    EXPECT_EQ(read(), "two\n");
    EXPECT_TRUE(text_.flag);
}

// Keep mine: the file holds another program's text from then on.
TEST_F(DocumentFileTest, AnUndoToTheTextBeforeKeepMineIsAnEdit) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    FileStamp theirs = file_->baseline()->stamp;
    theirs.hash = theirs.hash.value_or(0) + 1;
    type("two\n");
    file_->set_baseline_stamp(theirs);
    undo_to("one\n");
    EXPECT_TRUE(text_.flag);
}

// Its time alone is another one, as after `touch`: the bytes decide, not a question.
TEST_F(DocumentFileTest, AFileThatWasOnlyTouchedIsSavedWithoutAQuestion) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    const struct timespec times[2] = {{1500000000, 0}, {1500000000, 0}};
    ASSERT_EQ(utimensat(AT_FDCWD, path_.c_str(), times, 0), 0);
    type("two\n");
    EXPECT_EQ(save(), Outcome::Saved);
    EXPECT_EQ(read(), "two\n");
    write("own\n"); // of the same length
    type("six\n");
    EXPECT_EQ(save(), Outcome::ChangedOnDisk);
    EXPECT_EQ(read(), "own\n");
}

TEST_F(DocumentFileTest, AnotherProgramsChangeIsNotWrittenOver) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    write("somebody else's\n");
    type("two\n");
    EXPECT_EQ(save(), Outcome::ChangedOnDisk);
    EXPECT_EQ(read(), "somebody else's\n");
    EXPECT_TRUE(text_.flag);
    EXPECT_EQ(save(true), Outcome::Saved);
    EXPECT_EQ(read(), "two\n");
}

TEST_F(DocumentFileTest, AFileThatHoldsSomethingElseKeepsTheTextEdited) {
    type("one\n");
    file_->set_saved_checker(
        [this](const std::string& path, const std::string& text, const TextFormat& format) {
            write("rubbish");
            return vermilion::check_saved_file(path, text, format);
        },
        5000);
    EXPECT_EQ(save(), Outcome::NotKept);
    EXPECT_EQ(file_->read_back(), ReadBack::Differs);
    EXPECT_TRUE(text_.flag);
    EXPECT_EQ(edited_, 1); // a recovery copy is needed
    undo_to("one\n");
    EXPECT_TRUE(text_.flag);
    file_->set_saved_checker(vermilion::check_saved_file, 5000);
    EXPECT_EQ(save(), Outcome::Saved); // its own rubbish needs no question
    EXPECT_FALSE(text_.flag);
}

TEST_F(DocumentFileTest, ALateAnswerIsTakenWhenItComes) {
    type("one\n");
    const auto go = std::make_shared<std::atomic<bool>>(false);
    file_->set_saved_checker(
        [go](const std::string& path, const std::string& text, const TextFormat& format) {
            while (!*go) {
                g_usleep(1000);
            }
            return vermilion::check_saved_file(path, text, format);
        },
        50);
    EXPECT_EQ(save(), Outcome::NotReadBack);
    EXPECT_TRUE(text_.flag);
    *go = true;
    ASSERT_TRUE(pump_until([this] { return late_ == 1; }));
    EXPECT_EQ(file_->read_back(), ReadBack::Same);
    EXPECT_FALSE(text_.flag);
}

TEST_F(DocumentFileTest, AFailedSaveChangesNothing) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    const FileStamp before = file_->baseline()->stamp;
    type("two\n");
    const std::size_t count = outcomes_.size();
    file_->save(root_ + "/no/such/folder.txt", TextFormat{}, false, true);
    ASSERT_TRUE(pump_until([&] { return outcomes_.size() > count; }));
    EXPECT_EQ(outcomes_.back(), Outcome::Failed);
    EXPECT_TRUE(text_.flag);
    ASSERT_TRUE(file_->baseline());
    EXPECT_EQ(file_->baseline()->stamp.mtime_us, before.mtime_us);
    EXPECT_EQ(file_->baseline()->path, path_);
}

TEST_F(DocumentFileTest, AnUndoAfterAMergeKnowsTheFileAsBefore) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    const std::int64_t before = file_->baseline()->stamp.mtime_us;
    const auto theirs = std::make_shared<const std::string>("one\ntheirs\n");
    FileStamp stamp = file_->baseline()->stamp;
    stamp.mtime_us += 1000000;
    text_.now = *theirs;
    file_->merged(stamp, FileText{theirs, TextFormat{}});
    EXPECT_EQ(file_->baseline()->stamp.mtime_us, before + 1000000);
    EXPECT_EQ(file_->merge_base().text, theirs);
    undo_to("one\n");
    EXPECT_EQ(behind_merge_, 1);
    EXPECT_EQ(file_->baseline()->stamp.mtime_us, before); // so the next save asks
    EXPECT_TRUE(text_.flag);
    undo_to("");
    EXPECT_EQ(behind_merge_, 1); // once
}

TEST_F(DocumentFileTest, BehindAReloadTheFileIsAnotherOne) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    read_again("theirs\n", 2);
    go_to("one\n", 1);
    EXPECT_EQ(behind_merge_, 1); // the file is looked at, and the bar comes
    EXPECT_TRUE(text_.flag);
    EXPECT_EQ(save(), Outcome::ChangedOnDisk);
    EXPECT_EQ(read(), "theirs\n");
    go_to("theirs\n", 2);
    EXPECT_FALSE(text_.flag);
    type("more\n");
    EXPECT_EQ(save(), Outcome::Saved);
    EXPECT_EQ(read(), "more\n");
    go_to("one\n", 1); // the save has written the file: it is the document's
    EXPECT_EQ(save(), Outcome::Saved);
    EXPECT_EQ(read(), "one\n");
}

// Three texts of the file, one behind the other, and each knows its own.
TEST_F(DocumentFileTest, EveryReloadIsRemembered) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    read_again("two\n", 2);
    type("two and more\n");
    read_again("three\n", 3);
    read_again("four\n", 4); // one step with the last
    for (int round = 0; round < 2; ++round) {
        go_to("two and more\n", 2);
        EXPECT_EQ(save(), Outcome::ChangedOnDisk);
        go_to("one\n", 1);
        EXPECT_EQ(save(), Outcome::ChangedOnDisk);
        go_to("two\n", 2);
        EXPECT_EQ(save(), Outcome::ChangedOnDisk);
        go_to("four\n", 4);
        EXPECT_FALSE(text_.flag);
    }
    EXPECT_EQ(read(), "four\n");
}

// The Undo came while a save was under way, and that save failed: the file is still theirs.
TEST_F(DocumentFileTest, AnUndoBehindAReloadDuringASaveThatFailsStillAsks) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    read_again("theirs\n", 2);
    type("theirs and mine\n");
    const std::size_t count = outcomes_.size();
    file_->save(root_ + "/no/such/folder.txt", TextFormat{}, false, true);
    ASSERT_TRUE(file_->saving());
    go_to("one\n", 1);
    ASSERT_TRUE(pump_until([&] { return outcomes_.size() > count; }));
    ASSERT_EQ(outcomes_.back(), Outcome::Failed);
    EXPECT_EQ(behind_merge_, 1);
    EXPECT_EQ(save(), Outcome::ChangedOnDisk);
    EXPECT_EQ(read(), "theirs\n");
}

// Behind the reload lies a merge, and behind that the text from before it.
TEST_F(DocumentFileTest, BehindAReloadAMergeIsStillKnown) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    const std::int64_t before = file_->baseline()->stamp.mtime_us;
    const auto theirs = std::make_shared<const std::string>("one\ntheirs\n");
    FileStamp stamp = file_->baseline()->stamp;
    stamp.mtime_us += 1000000;
    text_.now = *theirs;
    file_->merged(stamp, FileText{theirs, TextFormat{}});
    read_again("new\n", 2);
    go_to(*theirs, 1);
    EXPECT_EQ(file_->baseline()->stamp.mtime_us, before + 1000000);
    go_to("one\n", 1);
    EXPECT_EQ(file_->baseline()->stamp.mtime_us, before);
}

// Whatever way led there: a text whose version of the file nobody knows is not written over it.
TEST_F(DocumentFileTest, WhereNobodyKnowsASaveAsks) {
    type("one\n");
    file_->set_saved_checker(
        [](const std::string&, const std::string&, const TextFormat&) { return SavedCheck{}; },
        5000);
    ASSERT_EQ(save(), Outcome::NotReadBack);
    file_->set_saved_checker(vermilion::check_saved_file, 5000);
    read_again("theirs\n", 2);
    go_to("one\n", 1);
    EXPECT_EQ(save(), Outcome::ChangedOnDisk);
    EXPECT_EQ(read(), "theirs\n");
}

// The file could not be read back, and another program writes it then: the next save knows what
// this one wrote, and asks. Unless the file is still that.
TEST_F(DocumentFileTest, ASaveThatWasNotReadBackKnowsWhatItWrote) {
    for (const bool others : {false, true}) {
        type("one\n");
        file_->set_saved_checker(
            [](const std::string&, const std::string&, const TextFormat&) { return SavedCheck{}; },
            5000);
        ASSERT_EQ(save(true), Outcome::NotReadBack);
        file_->set_saved_checker(vermilion::check_saved_file, 5000);
        if (others) {
            write("two\n"); // as long as ours
        }
        type("one and more\n");
        EXPECT_EQ(save(), others ? Outcome::ChangedOnDisk : Outcome::Saved);
        EXPECT_EQ(read(), others ? "two\n" : "one and more\n");
    }
}

// During a save that is not read back, Undo goes behind a reload and behind a merge before that.
TEST_F(DocumentFileTest, UndosBehindAReloadAndAMergeDuringASaveAreBothSeen) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    write("theirs\n");
    struct stat found {};
    ASSERT_EQ(stat(path_.c_str(), &found), 0);
    const auto theirs = std::make_shared<const std::string>("theirs\n");
    FileStamp stamp;
    stamp.size = theirs->size();
    stamp.hash = vermilion::hash_bytes(theirs->data(), theirs->size());
    stamp.mtime_us = found.st_mtim.tv_sec * G_USEC_PER_SEC + found.st_mtim.tv_nsec / 1000;
    text_.now = "one\ntheirs\n";
    file_->merged(stamp, FileText{theirs, TextFormat{}});
    read_again("theirs\n", 2);
    file_->set_saved_checker(
        [](const std::string&, const std::string&, const TextFormat&) { return SavedCheck{}; },
        5000);
    const std::size_t count = outcomes_.size();
    file_->save(path_, TextFormat{}, false, false);
    go_to("one\ntheirs\n", 1);
    go_to("one\n", 1);
    ASSERT_TRUE(pump_until([&] { return outcomes_.size() > count; }));
    ASSERT_EQ(outcomes_.back(), Outcome::NotReadBack);
    file_->set_saved_checker(vermilion::check_saved_file, 5000);
    EXPECT_EQ(save(), Outcome::ChangedOnDisk);
    EXPECT_EQ(read(), "theirs\n");
}

// A good save counts for the texts from before it, and for no reading that came after.
TEST_F(DocumentFileTest, ASaveBetweenTwoReloadsIsWhatTheOldTextKnows) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    read_again("two\n", 2);
    ASSERT_EQ(save(true), Outcome::Saved);
    go_to("one\n", 1);
    go_to("two\n", 2);
    read_again("three\n", 3); // one step with the last: no Undo comes to 2 any more
    go_to("one\n", 1);
    EXPECT_EQ(save(), Outcome::ChangedOnDisk);
    EXPECT_EQ(read(), "three\n");
}

TEST_F(DocumentFileTest, ItMayGoInTheMiddleOfASave) {
    type("one\n");
    file_->save(path_, TextFormat{}, false, false);
    file_.reset();
    const gint64 end = g_get_monotonic_time() + 200 * 1000;
    pump_until([end] { return g_get_monotonic_time() > end; });
    EXPECT_TRUE(outcomes_.empty());
}

} // namespace
