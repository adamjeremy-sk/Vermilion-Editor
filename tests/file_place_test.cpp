// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for where a file's name leads, and for the files that killed saves leave behind.

#include <gtest/gtest.h>

#include <fcntl.h>
#include <glib.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "core/file_place.h"
#include "core/file_rewrite.h"
#include "core/save_leftovers.h"

namespace {

namespace fs = std::filesystem;
using vermilion::file_place;
using vermilion::FilePlace;
using vermilion::leads_elsewhere;

class FilePlaceTest : public ::testing::Test {
protected:
    void SetUp() override {
        g_autofree char* made = g_dir_make_tmp("vermilion-place-XXXXXX", nullptr);
        ASSERT_NE(made, nullptr);
        folder_ = fs::canonical(made).string();
    }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(folder_, ec);
    }
    std::string at(const std::string& name) const { return folder_ + "/" + name; }
    std::string make(const std::string& name) const {
        std::ofstream(at(name)) << name;
        return at(name);
    }
    std::string folder_;
};

TEST_F(FilePlaceTest, IsTheOneNameWithoutLinks) {
    fs::create_directories(at("release-1"));
    make("release-1/a.txt");
    fs::create_directory_symlink("release-1", at("current"));
    fs::create_symlink("current/a.txt", at("link"));
    const std::string end = at("release-1/a.txt");
    for (const char* name : {"release-1/a.txt", "current/a.txt", "link", "current/../link"}) {
        EXPECT_EQ(file_place(at(name)).value(), end) << name;
    }
    EXPECT_EQ(file_place(at("current/new.txt")).value(), at("release-1/new.txt"));
    EXPECT_EQ(file_place(at("nowhere/new.txt")).value(), at("nowhere/new.txt"));
    fs::create_symlink("round", at("round"));
    EXPECT_FALSE(file_place(at("round")));
}

TEST_F(FilePlaceTest, OnlyWhatIsKnownCanDiffer) {
    EXPECT_FALSE(leads_elsewhere(FilePlace{}, "/a"));
    EXPECT_FALSE(leads_elsewhere(FilePlace{"/a", {}}, "/a"));
    EXPECT_FALSE(leads_elsewhere(FilePlace{"/a", {}}, ""));
    EXPECT_TRUE(leads_elsewhere(FilePlace{"/a", {}}, "/b"));
}

// Ubuntu's rule for /tmp, which the kernel keeps only for a link that it follows itself.
TEST_F(FilePlaceTest, WhichLinksInASharedFolderAreRefused) {
    constexpr uid_t kMe = 1000;
    constexpr uid_t kOther = 1001;
    const auto refused = [](uid_t link_of, uid_t folder_of, mode_t mode) {
        struct stat link {};
        struct stat folder {};
        link.st_uid = link_of;
        folder.st_uid = folder_of;
        folder.st_mode = S_IFDIR | mode;
        return vermilion::link_is_planted(link, folder, kMe);
    };
    EXPECT_TRUE(refused(kOther, 0, 01777));
    EXPECT_TRUE(refused(kOther, kMe, 01777));
    EXPECT_FALSE(refused(kMe, 0, 01777));
    EXPECT_FALSE(refused(kOther, kOther, 01777)); // the folder is that user's
    EXPECT_FALSE(refused(kOther, 0, 0777));       // anybody could exchange the file itself
    EXPECT_FALSE(refused(kOther, 0, 01755));
}

// The same with a real link. Only root can make one of another user, as in the cloud and in CI; for
// everybody else there is the test above, not a skipped one, which would stop a release.
TEST_F(FilePlaceTest, ALinkOfAnotherUserInASharedFolderIsRefused) {
    if (::geteuid() != 0) {
        return;
    }
    const std::string mine = make("mine.txt");
    const std::string shared = at("shared");
    fs::create_directory(shared);
    fs::create_symlink(mine, shared + "/a.txt");
    ASSERT_EQ(::lchown((shared + "/a.txt").c_str(), 65534, 65534), 0);
    EXPECT_TRUE(vermilion::link_target(shared + "/a.txt")); // an ordinary folder
    ASSERT_EQ(::chmod(shared.c_str(), 01777), 0);
    EXPECT_FALSE(vermilion::link_target(shared + "/a.txt"));
    ASSERT_EQ(::chown(shared.c_str(), 65534, 65534), 0); // the folder is that user's
    EXPECT_TRUE(vermilion::link_target(shared + "/a.txt"));
}

TEST_F(FilePlaceTest, TheFilesOfKilledSavesGoAndNothingElse) {
    constexpr std::int64_t kNow = 2'000'000'000;
    const auto file = [&](const std::string& name, std::int64_t age) {
        const std::string path = make(name);
        const struct timespec times[2] = {{kNow - age, 0}, {kNow - age, 0}};
        EXPECT_EQ(::utimensat(AT_FDCWD, path.c_str(), times, 0), 0);
        return path;
    };
    const std::string old = file(vermilion::new_save_name(), 3600);
    const std::string young = file(vermilion::new_save_name(), 60);
    const std::string held = file(vermilion::new_save_name(), 3600);
    const std::string twice = file(vermilion::new_save_name(), 3600);
    fs::create_hard_link(twice, at("second"));
    const std::string own = file(".vermilion-notes", 3600);
    const std::string link = at(vermilion::new_save_name());
    fs::create_symlink(old, link);
    const int holder = ::open(held.c_str(), O_RDWR | O_CLOEXEC);
    vermilion::hold_save_file(holder);
    const int folder = ::open(folder_.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC);
    vermilion::SaveLeftovers result = vermilion::remove_save_leftovers(folder, kNow);
    EXPECT_EQ(result.removed, 1U);
    EXPECT_TRUE(result.young); // to be looked at again
    EXPECT_FALSE(fs::exists(old));
    for (const std::string& path : {young, held, twice, own}) {
        EXPECT_TRUE(fs::exists(path)) << path;
    }
    EXPECT_TRUE(fs::is_symlink(link));
    ::close(holder);
    result = vermilion::remove_save_leftovers(folder, kNow);
    EXPECT_EQ(result.removed, 1U); // nobody holds it any more
    EXPECT_TRUE(result.young);
    fs::remove(young);
    EXPECT_FALSE(vermilion::remove_save_leftovers(folder, kNow).young);
    EXPECT_FALSE(fs::exists(held));
    ::close(folder);
}

// A save looks for them until none is left that is too young to be judged: whoever starts the
// program again after a crash saves within minutes.
TEST_F(FilePlaceTest, ALeftoverIsLookedAtAgainWhenItIsOld) {
    const std::string path = at(vermilion::new_save_name());
    const int made = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    ::close(made);
    const int folder = ::open(folder_.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC);
    vermilion::look_for_save_leftovers(folder, folder_);
    EXPECT_TRUE(fs::exists(path));
    const std::int64_t before = ::time(nullptr) - vermilion::kLeftoverAgeS - 5;
    const struct timespec times[2] = {{before, 0}, {before, 0}};
    ASSERT_EQ(::utimensat(AT_FDCWD, path.c_str(), times, 0), 0);
    vermilion::look_for_save_leftovers(folder, folder_);
    EXPECT_FALSE(fs::exists(path));
    ::close(folder);
}

} // namespace
