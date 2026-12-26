// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The steps of a save on an open file, with the ways in which file systems differ.

#include "core/file_bytes.h"

#include <fcntl.h>
#include <linux/magic.h>
#include <sys/statvfs.h>
#include <sys/vfs.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <vector>

namespace vermilion {

namespace {

constexpr std::size_t kReadBlock = 256 * 1024;

// Whether the file system writes changed bytes to a new place, so that writing over a file takes as
// much free space as writing a new one.
bool copies_on_write(int fd) {
    constexpr long kZfs = 0x2FC12FC1;
    constexpr long kBcachefs = static_cast<long>(0xCA451A4E);
    struct statfs fs {};
    return ::fstatfs(fd, &fs) == 0 && (fs.f_type == BTRFS_SUPER_MAGIC || fs.f_type == kZfs ||
                                       fs.f_type == kBcachefs || fs.f_type == NILFS_SUPER_MAGIC);
}

} // namespace

// Writes all of `bytes` at the start of the file; false with errno set.
bool write_all(int fd, std::string_view bytes) {
    std::size_t done = 0;
    while (done < bytes.size()) {
        const ssize_t n =
            ::pwrite(fd, bytes.data() + done, bytes.size() - done, static_cast<off_t>(done));
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n <= 0) {
            errno = n == 0 ? EIO : errno;
            return false;
        }
        done += static_cast<std::size_t>(n);
    }
    return true;
}

bool sync_file(int fd) {
    while (::fsync(fd) != 0) {
        // Some file systems have no such thing: what they were given is all that can be done.
        if (errno == EINVAL || errno == ENOTSUP || errno == ENOSYS) {
            return true;
        }
        if (errno != EINTR) {
            return false;
        }
    }
    return true;
}

// The bytes that are in the file now; false with errno set.
bool read_all(int fd, std::string& bytes) {
    std::vector<char> block(kReadBlock);
    for (;;) {
        const ssize_t n = ::pread(fd, block.data(), block.size(), static_cast<off_t>(bytes.size()));
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0) {
            return false;
        }
        if (n == 0) {
            return true;
        }
        bytes.append(block.data(), static_cast<std::size_t>(n));
    }
}

bool put_bytes(int fd, std::string_view bytes) {
    return write_all(fd, bytes) && ::ftruncate(fd, static_cast<off_t>(bytes.size())) == 0 &&
           sync_file(fd);
}

// Asks for the space of `size` bytes before one of them is written; false with errno set when it is
// not there. What a failed attempt has got it gives back: ext4 keeps it for the file, beyond its
// end, and the disk stays full for everybody.
bool reserve_space(int file, const struct stat& old, std::size_t size) {
    const auto wanted = static_cast<off_t>(size);
    if (copies_on_write(file)) {
        constexpr std::uint64_t kSlack = 1024 * 1024; // what the file system writes of its own
        struct statvfs room {};
        if (::fstatvfs(file, &room) == 0 &&
            static_cast<std::uint64_t>(room.f_bavail) * room.f_frsize < size + size / 32 + kSlack) {
            errno = ENOSPC;
            return false;
        }
        return true;
    }
    if (wanted <= old.st_size || ::fallocate(file, FALLOC_FL_KEEP_SIZE, 0, wanted) == 0 ||
        (errno != ENOSPC && errno != EDQUOT && errno != EFBIG)) {
        return true;
    }
    const int error = errno;
    if (::ftruncate(file, old.st_size) == 0) {
        const struct timespec times[2] = {old.st_atim, old.st_mtim};
        ::futimens(file, times); // the truncate has set a new time, and nothing has changed
    }
    errno = error;
    return false;
}

// Puts the old bytes back. Where changed bytes go to a new place the disk may be full of the new
// ones: once they are given up on the disk too, there is room again.
bool put_back(int file, std::string_view before) {
    constexpr int kTries = 3;
    for (int i = 0; i < kTries; ++i) {
        if (put_bytes(file, before)) {
            return true;
        }
        if (errno != ENOSPC && errno != EDQUOT) {
            return false;
        }
        ::syncfs(file);
    }
    return false;
}

} // namespace vermilion
