// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for a save whose name leads to another file by now, for one that leaves the file in pieces,
// and for a window that goes before the first byte.

#include <fcntl.h>
#include <sys/stat.h>

#include "core/save_messages.h"
#include "core/save_watch.h"
#include "own_text_util.h"
#include "read_back_test_util.h"

namespace {

using namespace read_back_test;
using vermilion::FileStamp;
using vermilion::TextFormat;
using vermilion::test::type_in;

class ElsewhereTest : public ReadBackTest {
protected:
    void SetUp() override {
        ReadBackTest::SetUp();
        if (IsSkipped() || HasFatalFailure()) {
            return;
        }
        home_ = folder_ + "/home";
        fs::create_directory(home_);
    }
    // The other user's swap: the file is now a link.
    void swap_for_a_link(const std::string& target) {
        fs::remove(path_);
        fs::create_symlink(target, path_);
    }
    void expect_refused(const std::string& target) {
        outcomes_.clear();
        errors_.clear();
        std::optional<bool> saved;
        saves_->save(id_, [&saved](bool ok) { saved = ok; });
        ASSERT_TRUE(pump_until([&saved] { return saved.has_value(); }));
        EXPECT_FALSE(*saved);
        EXPECT_EQ(outcomes_,
                  std::vector<DocumentSaver::Outcome>{DocumentSaver::Outcome::LeadsElsewhere});
        ASSERT_EQ(errors_.size(), 1U);
        EXPECT_NE(errors_.front().find(target), std::string::npos);
        EXPECT_TRUE(list_.find(id_)->modified);
    }
    std::string home_;
};

// SECURITY-1 of 0.9.1: nothing is made, and nothing is written over, where another user has led the
// name, whatever size and time the file there has.
TEST_F(ElsewhereTest, ALinkThatTookTheFilesPlaceIsNotFollowed) {
    const std::string target = fs::canonical(home_).string() + "/profile";
    swap_for_a_link(target);
    expect_refused(target);
    EXPECT_FALSE(fs::exists(target));
    write_file(target, "one\n");
    const FileStamp known = tabs_->editor(id_)->baseline()->stamp;
    const struct timespec time {
        known.mtime_us / 1000000, (known.mtime_us % 1000000) * 1000
    };
    const struct timespec times[2] = {time, time};
    ASSERT_EQ(::utimensat(AT_FDCWD, target.c_str(), times, 0), 0);
    expect_refused(target);
    EXPECT_EQ(read_file(target), "one\n");
}

TEST_F(ElsewhereTest, SaveAsUnderTheSameNameGoesWhereItLeadsNow) {
    const std::string target = fs::canonical(home_).string() + "/profile";
    swap_for_a_link(target);
    std::optional<bool> saved;
    saves_->save_to(id_, path_, [&saved](bool ok) { saved = ok; });
    ASSERT_TRUE(pump_until([&saved] { return saved.has_value(); }));
    EXPECT_TRUE(*saved);
    EXPECT_EQ(read_file(target), "two\none\n");
    EXPECT_TRUE(fs::is_symlink(path_));
    // From now on that is the document's place.
    type_in((*tabs_->editor(id_)->document()), "x");
    EXPECT_TRUE(save_and_wait());
    EXPECT_EQ(read_file(target), "two\nxone\n");
}

// A file made private while it was open, and deleted then, comes back private (FILES-5 of 0.9.1).
TEST_F(ElsewhereTest, AFileThatIsGoneComesBackWithItsLatestMode) {
    watch();
    ASSERT_EQ(::chmod(path_.c_str(), 0600), 0);
    external_->check(id_);
    ASSERT_TRUE(pump_until([this] {
        const auto mode = tabs_->editor(id_)->place().mode;
        return mode && (*mode & 07777) == 0600;
    }));
    fs::remove(path_);
    EXPECT_TRUE(save_and_wait());
    struct stat st {};
    ASSERT_EQ(::stat(path_.c_str(), &st), 0);
    EXPECT_EQ(st.st_mode & 07777, 0600U);
}

// After a crash the copy is all that is known of the file: where its name led, and its mode.
TEST_F(ElsewhereTest, ARecoveredDocumentKnowsItsPlace) {
    DocumentTabs::Recovered recovered;
    recovered.path = folder_ + "/b.txt";
    recovered.file_version = 1;
    recovered.place = vermilion::FilePlace{fs::canonical(folder_).string() + "/b.txt", 0600};
    recovered.text = "kept\n";
    id_ = tabs_->add_recovered(std::move(recovered));
    path_ = folder_ + "/b.txt";
    const std::string target = fs::canonical(home_).string() + "/profile";
    fs::create_symlink(target, path_);
    expect_refused(target);
    EXPECT_FALSE(fs::exists(target));
    fs::remove(path_);
    EXPECT_TRUE(save_and_wait());
    struct stat st {};
    ASSERT_EQ(::stat(path_.c_str(), &st), 0);
    EXPECT_EQ(st.st_mode & 07777, 0600U);
}

// FILES-4 of 0.9.1: no Reload, which would take the good text away.
TEST_F(ElsewhereTest, AFileInPiecesLeadsToSaveAs) {
    fs::create_hard_link(path_, folder_ + "/second.txt");
    watch();
    // A disk that could not even take the old bytes back.
    tabs_->editor(id_)->set_saved_checker(
        [](const std::string& path, const std::string& text, const TextFormat& format) {
            write_file(path, "twe\n");
            return vermilion::check_saved_file(path, text, format);
        });
    outcomes_.clear();
    std::optional<bool> saved;
    {
        const FullDisk full(2);
        saves_->save(id_, [&saved](bool ok) { saved = ok; });
        ASSERT_TRUE(pump_until([&saved] { return saved.has_value(); }));
    }
    EXPECT_FALSE(*saved);
    EXPECT_EQ(outcomes_, std::vector<DocumentSaver::Outcome>{DocumentSaver::Outcome::Harmed});
    ASSERT_TRUE(pump_until([] { return question_button("Save As") != nullptr; }));
    ASSERT_TRUE(pump_until([this] { return tabs_->editor(id_)->banner_visible(); }));
    EXPECT_EQ(tabs_->editor(id_)->banner_text(),
              vermilion::banner_text(BannerKind::HalfSaved, "a.txt"));
    EXPECT_NE(button_in(tabs_->editor(id_)->widget(), "Save Again"), nullptr);
    EXPECT_NE(button_in(tabs_->editor(id_)->widget(), "Save As"), nullptr);
    EXPECT_EQ(button_in(tabs_->editor(id_)->widget(), "Reload"), nullptr);
    EXPECT_TRUE(list_.find(id_)->modified);
}

// The same for a file that Save As writes over: the document's own is as it was, the other is not.
TEST_F(ElsewhereTest, SaveAsThatLeavesAnotherFileInPiecesSaysSo) {
    const std::string other = folder_ + "/other.txt";
    write_file(other, std::string(400, 'o'));
    fs::create_hard_link(other, folder_ + "/second.txt");
    outcomes_.clear();
    std::optional<bool> saved;
    {
        const FullDisk full(2);
        saves_->save_to(id_, other, [&saved](bool ok) { saved = ok; });
        ASSERT_TRUE(pump_until([&saved] { return saved.has_value(); }));
    }
    EXPECT_FALSE(*saved);
    EXPECT_EQ(outcomes_, std::vector<DocumentSaver::Outcome>{DocumentSaver::Outcome::Harmed});
    EXPECT_TRUE(pump_until([] { return question_button("Save As") != nullptr; }));
    EXPECT_FALSE(tabs_->editor(id_)->banner_visible()); // its own file is whole
    EXPECT_EQ(read_file(path_), "one\n");
}

// RESILIENCE-1 of 0.9.1: the window goes while the save still looks at its disk. The copies are all
// there is of the text.
TEST_F(ElsewhereTest, AWindowThatGoesBeforeTheFirstByteKeepsTheCopies) {
    bool copies_deleted = false;
    saves_->save(id_);
    EXPECT_TRUE(vermilion::saves_under_way()); // from the key on
    vermilion::after_saves([&copies_deleted] { copies_deleted = true; });
    tabs_.reset();
    EXPECT_TRUE(vermilion::end_saves(std::chrono::seconds(10)));
    EXPECT_FALSE(copies_deleted);
    // A save that has written its file lets them go.
    vermilion::after_saves([&copies_deleted] { copies_deleted = true; });
    EXPECT_TRUE(copies_deleted);
}

} // namespace
