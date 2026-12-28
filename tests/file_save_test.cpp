// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for save_file: what a save keeps of a file, and what is left when it fails.

#include <gtest/gtest.h>

#include <fcntl.h>
#include <glib.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include <sys/resource.h>

#include "core/file_save.h"

namespace {

namespace fs = std::filesystem;
using vermilion::FileSave;
using vermilion::FileSaveEnd;
using vermilion::FileSaveResult;
using vermilion::save_file;

class FileSaveTest : public ::testing::Test {
protected:
    void SetUp() override {
        g_autofree char* made = g_dir_make_tmp("vermilion-save-XXXXXX", nullptr);
        ASSERT_NE(made, nullptr);
        folder_ = made;
    }

    void TearDown() override {
        std::error_code ec;
        fs::permissions(folder_, fs::perms::owner_all, ec);
        fs::remove_all(folder_, ec);
    }

    std::string make(const std::string& name, const std::string& bytes, mode_t mode = 0644) {
        const std::string path = folder_ + "/" + name;
        std::ofstream(path, std::ios::binary) << bytes;
        ::chmod(path.c_str(), mode);
        return path;
    }

    static std::string read(const std::string& path) {
        std::ostringstream text;
        text << std::ifstream(path, std::ios::binary).rdbuf();
        return text.str();
    }

    static struct stat look(const std::string& path) {
        struct stat st {};
        ::lstat(path.c_str(), &st);
        return st;
    }

    std::size_t files() const {
        std::size_t count = 0;
        for ([[maybe_unused]] const auto& entry : fs::directory_iterator(folder_)) {
            ++count;
        }
        return count;
    }

    static FileSave plain(const std::string& path, bool in_place = false) {
        FileSave save;
        save.path = path;
        save.in_place = in_place;
        return save;
    }

    std::string folder_;
};

TEST_F(FileSaveTest, ANewFileTakesThePlaceOfTheOldOneAndItsMode) {
    for (const mode_t mode : {0600, 0644, 0664, 0755, 0777}) {
        const std::string path = make("a.txt", "old", mode);
        const ino_t before = look(path).st_ino;
        EXPECT_EQ(save_file(plain(path), "new text").end, FileSaveEnd::Written);
        EXPECT_EQ(read(path), "new text");
        EXPECT_NE(look(path).st_ino, before);
        EXPECT_EQ(look(path).st_mode & 07777, mode);
        EXPECT_EQ(files(), 1U);
    }
}

TEST_F(FileSaveTest, AMissingFileGetsTheModeItHad) {
    const std::string path = folder_ + "/gone.txt";
    FileSave save = plain(path);
    save.mode = S_IFREG | 0600;
    EXPECT_EQ(save_file(save, "secret").end, FileSaveEnd::Written);
    EXPECT_EQ(look(path).st_mode & 07777, 0600U);
    const std::string fresh = folder_ + "/fresh.txt";
    const mode_t mask = ::umask(027);
    EXPECT_EQ(save_file(plain(fresh), "x").end, FileSaveEnd::Written);
    ::umask(mask);
    EXPECT_EQ(look(fresh).st_mode & 07777, 0640U);
}

TEST_F(FileSaveTest, AttributesComeAlong) {
    const std::string path = make("a.txt", "old");
    if (::setxattr(path.c_str(), "user.comment", "hello", 5, 0) != 0) {
        GTEST_SKIP() << "no extended attributes here";
    }
    EXPECT_EQ(save_file(plain(path), "new").end, FileSaveEnd::Written);
    char value[16] = {};
    EXPECT_EQ(::getxattr(path.c_str(), "user.comment", value, sizeof value), 5);
    EXPECT_STREQ(value, "hello");
}

// An access list: the group's permission bits are its mask, so a file that lost the list would be
// open to its group.
TEST_F(FileSaveTest, TheAccessListComesAlong) {
    const std::string path = make("a.txt", "old", 0600);
    // user::rw-, user:65534:rw-, group::---, mask::rw-, other::---
    const unsigned char list[] = {2,    0,    0,    0,    1,    0,    6,    0,    0xff, 0xff, 0xff,
                                  0xff, 2,    0,    6,    0,    0xfe, 0xff, 0,    0,    4,    0,
                                  0,    0,    0xff, 0xff, 0xff, 0xff, 0x10, 0,    6,    0,    0xff,
                                  0xff, 0xff, 0xff, 0x20, 0,    0,    0,    0xff, 0xff, 0xff, 0xff};
    if (::setxattr(path.c_str(), "system.posix_acl_access", list, sizeof list, 0) != 0) {
        GTEST_SKIP() << "no access lists here: " << g_strerror(errno);
    }
    ASSERT_EQ(look(path).st_mode & 0777, 0660U);
    EXPECT_EQ(save_file(plain(path), "new").end, FileSaveEnd::Written);
    unsigned char now[64] = {};
    ASSERT_EQ(::getxattr(path.c_str(), "system.posix_acl_access", now, sizeof now),
              static_cast<ssize_t>(sizeof list));
    EXPECT_TRUE(std::equal(list, list + sizeof list, now));
    EXPECT_EQ(look(path).st_mode & 0777, 0660U);
}

TEST_F(FileSaveTest, AFileWithTwoNamesIsWrittenInPlaceAndKeepsBoth) {
    const std::string path = make("a.txt", "a long old text");
    const std::string other = folder_ + "/b.txt";
    ASSERT_EQ(::link(path.c_str(), other.c_str()), 0);
    EXPECT_EQ(save_file(plain(path), "new").end, FileSaveEnd::NeedsInPlace);
    EXPECT_EQ(read(path), "a long old text");
    EXPECT_EQ(save_file(plain(path, true), "new").end, FileSaveEnd::Written);
    EXPECT_EQ(read(other), "new");
    EXPECT_EQ(look(path).st_nlink, 2U);
    EXPECT_EQ(files(), 2U);
}

TEST_F(FileSaveTest, WhatIsNoRegularFileIsRefusedWithoutWaiting) {
    const std::string pipe = folder_ + "/pipe";
    ASSERT_EQ(::mkfifo(pipe.c_str(), 0600), 0);
    const std::string sub = folder_ + "/sub";
    ASSERT_EQ(::mkdir(sub.c_str(), 0700), 0);
    ::alarm(10); // a save that waits for the pipe's other end ends the program
    for (const bool in_place : {false, true}) {
        EXPECT_EQ(save_file(plain(pipe, in_place), "x").end, FileSaveEnd::Failed);
        EXPECT_EQ(save_file(plain(sub, in_place), "x").end, FileSaveEnd::Failed);
    }
    ::alarm(0);
    EXPECT_NE(save_file(plain(pipe), "x").error.find("not a regular file"), std::string::npos);
    EXPECT_TRUE(S_ISFIFO(look(pipe).st_mode));
}

TEST_F(FileSaveTest, AFileThatHasChangedIsNotWrittenOver) {
    const std::string path = make("a.txt", "theirs");
    FileSave save = plain(path);
    save.unchanged = [](const struct stat&) { return false; };
    EXPECT_EQ(save_file(save, "mine").end, FileSaveEnd::ChangedOnDisk);
    EXPECT_EQ(read(path), "theirs");
}

// Another program writes between the first look and the moment the new file takes its place.
TEST_F(FileSaveTest, AFileThatChangesDuringTheSaveIsNotWrittenOver) {
    const std::string path = make("a.txt", "old");
    FileSave save = plain(path);
    save.unchanged = [&](const struct stat&) {
        std::ofstream(path, std::ios::binary) << "theirs, and longer";
        return true;
    };
    EXPECT_EQ(save_file(save, "mine").end, FileSaveEnd::ChangedOnDisk);
    EXPECT_EQ(read(path), "theirs, and longer");
    EXPECT_EQ(files(), 1U);
}

// The old bytes are read first when a file is written in place, which takes time with a large one.
TEST_F(FileSaveTest, WhatIsAddedBeforeAWriteInPlaceIsNotCutOff) {
    const std::string path = make("a.txt", "old");
    ASSERT_EQ(::link(path.c_str(), (path + ".too").c_str()), 0);
    FileSave save = plain(path, true);
    save.unchanged = [&](const struct stat&) { // after the look, before the reading
        std::ofstream(path, std::ios::binary | std::ios::app) << " and theirs";
        return true;
    };
    EXPECT_EQ(save_file(save, "mine").end, FileSaveEnd::ChangedOnDisk);
    EXPECT_EQ(read(path), "old and theirs");
}

// It writes as many bytes, and puts the old time back.
TEST_F(FileSaveTest, AChangeDuringTheSaveIsSeenAlsoWhenItsTimeWasSetBack) {
    const std::string path = make("a.txt", "old");
    FileSave save = plain(path);
    save.unchanged = [&](const struct stat& seen) {
        g_usleep(20000); // the clock of the file system is coarse
        std::ofstream(path, std::ios::binary) << "new";
        const struct timespec times[2] = {seen.st_atim, seen.st_mtim};
        return ::utimensat(AT_FDCWD, path.c_str(), times, 0) == 0;
    };
    EXPECT_EQ(save_file(save, "mine").end, FileSaveEnd::Touched); // may be its rights alone
    EXPECT_EQ(read(path), "new");
    EXPECT_EQ(files(), 1U);
}

// A write that stops half way, as on a full disk: the limit on a file's size stands in for it.
class FileSaveLimitTest : public FileSaveTest {
protected:
    void SetUp() override {
        FileSaveTest::SetUp();
        before_ = std::signal(SIGXFSZ, SIG_IGN);
        ::getrlimit(RLIMIT_FSIZE, &old_);
    }
    void limit(rlim_t bytes) {
        struct rlimit now = old_;
        now.rlim_cur = bytes;
        ASSERT_EQ(::setrlimit(RLIMIT_FSIZE, &now), 0);
    }
    void TearDown() override {
        ::setrlimit(RLIMIT_FSIZE, &old_);
        std::signal(SIGXFSZ, before_);
        FileSaveTest::TearDown();
    }
    struct rlimit old_ {};
    void (*before_)(int) = nullptr;
};

TEST_F(FileSaveLimitTest, AWriteThatStopsHalfWayLeavesTheOldFile) {
    const std::string old(5000, 'o');
    const std::string path = make("a.txt", old);
    const std::string other = folder_ + "/b.txt";
    limit(8192);
    const FileSaveResult replaced = save_file(plain(path), std::string(20000, 'n'));
    EXPECT_EQ(replaced.end, FileSaveEnd::Failed);
    EXPECT_FALSE(replaced.error.empty());
    EXPECT_EQ(read(path), old);
    EXPECT_EQ(files(), 1U);
    ASSERT_EQ(::link(path.c_str(), other.c_str()), 0);
    const FileSaveResult in_place = save_file(plain(path, true), std::string(20000, 'n'));
    EXPECT_EQ(in_place.end, FileSaveEnd::Failed);
    EXPECT_FALSE(in_place.harmed);
    EXPECT_EQ(read(path), old);
}

// The rest needs an ordinary user: root may write everywhere.
class FileSaveUserTest : public FileSaveTest {
protected:
    void SetUp() override {
        if (::geteuid() == 0) {
            GTEST_SKIP() << "root may write everywhere";
        }
        FileSaveTest::SetUp();
    }
};

TEST_F(FileSaveUserTest, AFolderThatTakesNoFileMeansInPlace) {
    const std::string path = make("a.txt", "old");
    ASSERT_EQ(::chmod(folder_.c_str(), 0500), 0);
    EXPECT_EQ(save_file(plain(path), "new").end, FileSaveEnd::NeedsInPlace);
    EXPECT_EQ(save_file(plain(path, true), "new").end, FileSaveEnd::Written);
    EXPECT_EQ(read(path), "new");
}

TEST_F(FileSaveUserTest, AFileThatMayNotBeWrittenIsNotReplaced) {
    const std::string path = make("a.txt", "old", 0444);
    EXPECT_EQ(save_file(plain(path), "new").end, FileSaveEnd::Failed);
    EXPECT_EQ(read(path), "old");
}

} // namespace
