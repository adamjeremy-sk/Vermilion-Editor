// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for save_file on file systems that are not this one: their refusals are played by functions
// of this program that stand before the C library's.

#include <gtest/gtest.h>

#include <dirent.h>
#include <fcntl.h>
#include <glib.h>
#include <linux/magic.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/vfs.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include "core/file_save.h"
#include "core/open_file.h"
#include "core/regular_file.h"

namespace {

// What the system is to answer; nothing by itself.
struct Played {
    std::string watched; // the file that nobody may have open when another takes its place
    bool open_at_rename = false;
    bool no_modes = false; // fchmod()
    bool no_space = false; // fallocate()
    bool copies = false;   // the disk writes changed bytes to a new place, and is nearly full
    int truncated = 0;
    int rename_error = 0;
};
Played played;

bool has_open(const std::string& path) {
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd", ec)) {
        if (std::filesystem::read_symlink(entry.path(), ec) == path) {
            return true;
        }
    }
    return false;
}

} // namespace

extern "C" {
int renameat(int from, const char* old_name, int to, const char* new_name) noexcept {
    played.open_at_rename =
        played.open_at_rename || (!played.watched.empty() && has_open(played.watched));
    if (played.rename_error != 0) {
        errno = played.rename_error;
        return -1;
    }
    return static_cast<int>(::syscall(SYS_renameat2, from, old_name, to, new_name, 0));
}
int fchmod(int fd, mode_t mode) noexcept {
    if (played.no_modes) {
        errno = ENOTSUP;
        return -1;
    }
    return static_cast<int>(::syscall(SYS_fchmod, fd, mode));
}
int fallocate(int fd, int mode, off_t offset, off_t length) {
    if (played.no_space) {
        errno = ENOSPC;
        return -1;
    }
    return static_cast<int>(::syscall(SYS_fallocate, fd, mode, offset, length));
}
int ftruncate(int fd, off_t length) noexcept {
    ++played.truncated;
    return static_cast<int>(::syscall(SYS_ftruncate, fd, length));
}
int fstatfs(int fd, struct statfs* fs) noexcept {
    const int result = static_cast<int>(::syscall(SYS_fstatfs, fd, fs));
    if (played.copies) {
        fs->f_type = BTRFS_SUPER_MAGIC;
    }
    return result;
}
int fstatvfs(int fd, struct statvfs* room) noexcept {
    struct statfs fs {};
    const int result = static_cast<int>(::syscall(SYS_fstatfs, fd, &fs));
    *room = {};
    room->f_frsize = 4096;
    room->f_bavail = played.copies ? 10 : fs.f_bavail;
    return result;
}
}

namespace {

namespace fs = std::filesystem;
using vermilion::FileSave;
using vermilion::FileSaveEnd;
using vermilion::FileSaveResult;
using vermilion::save_file;

class FileSaveDisksTest : public ::testing::Test {
protected:
    void SetUp() override {
        played = Played{};
        g_autofree char* made = g_dir_make_tmp("vermilion-disks-XXXXXX", nullptr);
        ASSERT_NE(made, nullptr);
        folder_ = fs::canonical(made).string();
        path_ = folder_ + "/a.txt";
        write("old\n");
    }
    void TearDown() override {
        played = Played{};
        std::error_code ec;
        fs::remove_all(folder_, ec);
    }
    void write(const std::string& bytes) const {
        std::ofstream(path_, std::ios::binary | std::ios::trunc) << bytes;
    }
    std::string read() const {
        std::ostringstream text;
        text << std::ifstream(path_, std::ios::binary).rdbuf();
        return text.str();
    }
    FileSave save(bool in_place = false) const {
        FileSave save;
        save.path = path_;
        save.in_place = in_place;
        return save;
    }
    std::string folder_;
    std::string path_;
};

// "Not supported" (EOPNOTSUPP), "not implemented" (ENOSYS, a file system in user space without the
// call) and "exists" say as little about the file itself as "not permitted" does: it can be
// written.
TEST_F(FileSaveDisksTest, WhatCannotReplaceAFileWritesIntoIt) {
    for (const int error :
         {EPERM, EACCES, EXDEV, EBUSY, EOPNOTSUPP, ENOTSUP, ENOSYS, EEXIST, EINVAL}) {
        write("old\n");
        played.rename_error = error;
        EXPECT_EQ(save_file(save(), "new\n").end, FileSaveEnd::NeedsInPlace) << g_strerror(error);
        EXPECT_EQ(read(), "old\n");
        EXPECT_EQ(save_file(save(true), "new\n").end, FileSaveEnd::Written) << g_strerror(error);
        EXPECT_EQ(read(), "new\n");
        EXPECT_EQ(std::distance(fs::directory_iterator(folder_), fs::directory_iterator()), 1);
    }
}

TEST_F(FileSaveDisksTest, ADiskThatIsFullOrGoneIsNotWrittenInPlace) {
    for (const int error : {ENOSPC, EDQUOT, EIO, EROFS, ENOENT, ESTALE, ENOTCONN, ENOMEM}) {
        played.rename_error = error;
        const FileSaveResult result = save_file(save(), "new\n");
        EXPECT_EQ(result.end, FileSaveEnd::Failed) << g_strerror(error);
        EXPECT_FALSE(result.harmed);
        EXPECT_EQ(read(), "old\n");
    }
}

// sshfs and NFS give a file that is open another name before a new one takes its place, and with a
// connection that breaks then there is none (FILES-2 of 0.9.1).
TEST_F(FileSaveDisksTest, TheOldFileIsClosedBeforeItIsReplaced) {
    played.watched = path_;
    EXPECT_EQ(save_file(save(), "new\n").end, FileSaveEnd::Written);
    EXPECT_EQ(read(), "new\n");
    EXPECT_FALSE(played.open_at_rename);
}

TEST_F(FileSaveDisksTest, AFileThatIsGoneIsMadeAlsoWhereThereAreNoModes) {
    fs::remove(path_);
    played.no_modes = true;
    FileSave gone = save();
    gone.mode = S_IFREG | 0644;
    EXPECT_EQ(save_file(gone, "text\n").end, FileSaveEnd::Written);
    EXPECT_EQ(read(), "text\n");
    struct stat st {};
    ASSERT_EQ(::stat(path_.c_str(), &st), 0);
    EXPECT_EQ(st.st_mode & 07777, 0600U); // private, since nobody could say otherwise
}

// ext4 keeps the space that a failed attempt has got (FILES-1 of 0.9.1).
TEST_F(FileSaveDisksTest, SpaceThatDoesNotSufficeIsGivenBack) {
    struct stat before {};
    ASSERT_EQ(::stat(path_.c_str(), &before), 0);
    played.no_space = true;
    const FileSaveResult result = save_file(save(true), std::string(5000, 'n'));
    EXPECT_EQ(result.end, FileSaveEnd::Failed);
    EXPECT_FALSE(result.harmed);
    EXPECT_EQ(played.truncated, 1);
    EXPECT_EQ(read(), "old\n");
    struct stat after {};
    ASSERT_EQ(::stat(path_.c_str(), &after), 0);
    EXPECT_EQ(after.st_mtim.tv_sec, before.st_mtim.tv_sec);
    EXPECT_EQ(after.st_mtim.tv_nsec, before.st_mtim.tv_nsec);
}

// On btrfs a shorter text needs new space too, and so do the old bytes when they are put back
// (FILES-4 of 0.9.1).
TEST_F(FileSaveDisksTest, ADiskThatCopiesNeedsRoomForTheWholeText) {
    write(std::string(100000, 'o'));
    played.copies = true;
    const FileSaveResult result = save_file(save(true), std::string(90000, 'n'));
    EXPECT_EQ(result.end, FileSaveEnd::Failed);
    EXPECT_FALSE(result.harmed);
    EXPECT_EQ(read(), std::string(100000, 'o'));
    played.copies = false;
    EXPECT_EQ(save_file(save(true), std::string(90000, 'n')).end, FileSaveEnd::Written);
}

// A folder that has become a link since the path was looked up.
TEST_F(FileSaveDisksTest, AFolderThatWasReplacedIsRefused) {
    const std::string sub = folder_ + "/sub";
    const std::string other = folder_ + "/other";
    fs::create_directory(other);
    fs::create_directory_symlink(other, sub);
    FileSave into = save();
    into.path = sub + "/a.txt";
    into.exact_place = true;
    EXPECT_EQ(save_file(into, "text\n").end, FileSaveEnd::Failed);
    EXPECT_FALSE(fs::exists(other + "/a.txt"));
    into.path = other + "/a.txt";
    EXPECT_EQ(save_file(into, "text\n").end, FileSaveEnd::Written);
}

volatile std::sig_atomic_t asked = 0;

// Another program's lease on the file, as Samba has it: given back `delay_ms` after it is asked
// for (FILES-3 of 0.9.1).
class Lease {
public:
    Lease(const std::string& path, int delay_ms) : fd_(::open(path.c_str(), O_RDONLY | O_CLOEXEC)) {
        asked = 0;
        before_ = std::signal(SIGIO, [](int) { asked = 1; });
        taken_ = ::fcntl(fd_, F_SETLEASE, F_RDLCK) == 0;
        holder_ = std::thread([this, delay_ms] {
            for (int i = 0; i < 3000 && asked == 0 && !end_; ++i) {
                g_usleep(1000);
            }
            g_usleep(static_cast<gulong>(delay_ms) * 1000);
            ::fcntl(fd_, F_SETLEASE, F_UNLCK);
        });
    }
    ~Lease() {
        end_ = true;
        holder_.join();
        ::close(fd_);
        std::signal(SIGIO, before_);
    }
    bool taken() const { return taken_; }

private:
    int fd_;
    bool taken_ = false;
    std::atomic<bool> end_{false};
    void (*before_)(int) = nullptr;
    std::thread holder_;
};

TEST_F(FileSaveDisksTest, ALeaseIsWaitedFor) {
    const Lease lease(path_, 100);
    if (!lease.taken()) {
        GTEST_SKIP() << "no leases here";
    }
    EXPECT_EQ(save_file(save(), "new\n").end, FileSaveEnd::Written);
    EXPECT_EQ(read(), "new\n");
}

TEST_F(FileSaveDisksTest, ALeaseThatStaysEndsTheWait) {
    const Lease lease(path_, 400);
    if (!lease.taken()) {
        GTEST_SKIP() << "no leases here";
    }
    const int fd = vermilion::open_file(path_.c_str(), O_RDWR, 50'000);
    EXPECT_EQ(fd, -1);
    EXPECT_EQ(errno, EWOULDBLOCK);
}

} // namespace
