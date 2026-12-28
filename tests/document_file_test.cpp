// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests what an open text knows of its file, on real files and with a text that is only a string:
// no window and no display.

#include "flow/document_file.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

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
    void part_steps() override { ++parted; }

    std::string now;
    std::uint64_t reading = 1;
    bool flag = false;
    int parted = 0;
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
                [](const std::function<void()>& go_on) { go_on(); }, [this] { return format_; },
                [this](const vermilion::DocumentFormat& format) { format_ = format; }});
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
        scan.target = next_target_;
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
    std::string next_target_;
    vermilion::DocumentFormat format_;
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
    EXPECT_EQ(text_.parted, 1); // an Undo stops here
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

// The question told of one version, and the answer is about that one.
TEST_F(DocumentFileTest, SaveAnywayIsAboutTheVersionThatTheQuestionToldOf) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    type("mine\n");
    write("first\n");
    ASSERT_EQ(save(), Outcome::ChangedOnDisk);
    write("other\n"); // as long as the first
    EXPECT_EQ(save(true), Outcome::ChangedOnDisk);
    EXPECT_EQ(read(), "other\n");
    EXPECT_EQ(save(true), Outcome::Saved);
    EXPECT_EQ(read(), "mine\n");
}

// It could not be looked at when the question came, or the text was read again meanwhile: nobody
// has been told of what is there now.
TEST_F(DocumentFileTest, SaveAnywayOverAVersionThatNobodyKnowsAsksAgain) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    type("mine\n");
    write("half a ver");
    if (geteuid() != 0) { // who may read everything
        ASSERT_EQ(chmod(path_.c_str(), 0), 0);
        ASSERT_EQ(save(), Outcome::ChangedOnDisk);
        ASSERT_EQ(chmod(path_.c_str(), 0644), 0);
        write("a whole version\n");
        EXPECT_EQ(save(true), Outcome::ChangedOnDisk);
        EXPECT_EQ(read(), "a whole version\n");
        EXPECT_EQ(save(true), Outcome::Saved);
        EXPECT_EQ(read(), "mine\n");
    }
    write("second\n");
    ASSERT_EQ(save(), Outcome::ChangedOnDisk);
    read_again("second\n", 2);
    write("third\n");
    EXPECT_EQ(save(true), Outcome::ChangedOnDisk);
    EXPECT_EQ(read(), "third\n");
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
    // The save has written what the reload brought, too; the text from before never had it.
    go_to("one\n", 1);
    EXPECT_EQ(save(), Outcome::ChangedOnDisk);
    EXPECT_EQ(read(), "more\n");
    EXPECT_EQ(save(true), Outcome::Saved);
    EXPECT_EQ(read(), "one\n");
    go_to("more\n", 2); // a later reading: what the file holds now is all in the history
    EXPECT_EQ(save(), Outcome::Saved);
    EXPECT_EQ(read(), "more\n");
}

// Saved elsewhere the file is this program's alone, whatever text it gets.
TEST_F(DocumentFileTest, UnderANewNameNoReloadCameBefore) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    read_again("theirs\n", 2);
    path_ = root_ + "/b.txt";
    ASSERT_EQ(save(), Outcome::Saved);
    go_to("one\n", 1);
    EXPECT_EQ(save(), Outcome::Saved);
    EXPECT_EQ(read(), "one\n");
}

// Another program writes as soon as the save has. The bar tells of it, but the text never held it:
// behind a reload, for a recovery copy and after a save that failed that is not forgotten.
TEST_F(DocumentFileTest, WhatThePersonWasOnlyToldOfIsNotWhatTheTextIsMadeFrom) {
    for (const bool reload : {true, false}) {
        type("mine\n");
        file_->set_saved_checker(
            [this](const std::string& path, const std::string& text, const TextFormat& format) {
                write("theirs\n");
                return vermilion::check_saved_file(path, text, format);
            },
            5000);
        ASSERT_EQ(save(true), Outcome::NotKept);
        file_->set_saved_checker(vermilion::check_saved_file, 5000);
        const std::uint64_t theirs = vermilion::hash_bytes("theirs\n", 7);
        EXPECT_EQ(file_->baseline()->stamp.hash, theirs); // Save Again asks nothing
        EXPECT_NE(file_->baseline_for_copy(false)->stamp.hash, theirs);
        if (reload) {
            read_again("theirs\n", 2);
            go_to("mine\n", 1);
            EXPECT_EQ(save(), Outcome::ChangedOnDisk);
        } else {
            const std::size_t count = outcomes_.size();
            file_->save(root_ + "/no/such/folder.txt", TextFormat{}, false, true);
            ASSERT_TRUE(pump_until([&] { return outcomes_.size() > count; }));
            EXPECT_EQ(file_->read_back(), ReadBack::Differs); // and the bar stays
        }
        EXPECT_EQ(read(), "theirs\n");
    }
}

// The save that failed never touched the document's own file: a shorter one is another program's.
TEST_F(DocumentFileTest, AShortenedFileIsNotTakenForAHalfSave) {
    for (const std::string& left : {std::string("one\n"), std::string()}) {
        type("one\ntwo\n");
        ASSERT_EQ(save(true), Outcome::Saved);
        type("one\ntwo\nthree\n");
        write(left);
        const std::size_t count = outcomes_.size();
        file_->save(root_ + "/no/such/folder.txt", TextFormat{}, false, true);
        ASSERT_TRUE(pump_until([&] { return outcomes_.size() > count; }));
        EXPECT_EQ(save(), Outcome::ChangedOnDisk);
        EXPECT_EQ(read(), left);
    }
}

// Keep mine is about the text of that moment, not about one that an Undo brings back later.
TEST_F(DocumentFileTest, KeepMineEndsWithAReload) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    type("mine\n");
    write("theirs\n");
    FileStamp theirs;
    theirs.size = 7;
    theirs.mtime_us = 1;
    theirs.hash = vermilion::hash_bytes("theirs\n", 7);
    file_->set_baseline_stamp(theirs);
    EXPECT_EQ(file_->baseline_for_copy(false)->stamp.hash, theirs.hash); // agreed to
    read_again("theirs\n", 2);
    go_to("mine\n", 1);
    EXPECT_EQ(save(), Outcome::ChangedOnDisk);
    EXPECT_EQ(read(), "theirs\n");
}

// The person has not decided yet, so a copy must not say that the text knows the file.
TEST_F(DocumentFileTest, ACopyWithOpenPlacesOfAMergeNamesTheVersionBefore) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    const auto before = file_->baseline()->stamp.hash;
    FileStamp stamp;
    stamp.hash = 7;
    file_->merged(stamp, FileText{std::make_shared<const std::string>("two\n"), TextFormat{}});
    EXPECT_EQ(file_->baseline_for_copy(true)->stamp.hash, before);
    EXPECT_EQ(file_->baseline_for_copy(false)->stamp.hash, stamp.hash);
}

// The format and the place belong to the text as its letters do.
TEST_F(DocumentFileTest, AnUndoBehindAReloadBringsTheFormatBack) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    format_.format.line_ending = vermilion::LineEnding::CrLf;
    file_->keep_format();
    format_.format.line_ending = vermilion::LineEnding::Lf; // the list takes the reload's
    read_again("theirs\n", 2);
    go_to("one\n", 1);
    EXPECT_EQ(format_.format.line_ending, vermilion::LineEnding::CrLf);
    go_to("theirs\n", 2);
    EXPECT_EQ(format_.format.line_ending, vermilion::LineEnding::Lf);
}

TEST_F(DocumentFileTest, BehindAReloadThroughALinkASaveIsRefused) {
    type("one\n");
    ASSERT_EQ(save(), Outcome::Saved);
    const std::string other = root_ + "/private.txt";
    std::ofstream(other) << "private\n";
    fs::remove(path_);
    fs::create_symlink(other, path_);
    next_target_ = other;
    read_again("private\n", 2);
    go_to("one\n", 1);
    EXPECT_EQ(save(true), Outcome::LeadsElsewhere);
    EXPECT_EQ(read(), "private\n");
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
