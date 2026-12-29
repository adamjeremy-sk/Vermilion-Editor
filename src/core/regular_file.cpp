// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// RegularFile: look before opening, open without waiting, refuse what is not a regular file, read
// up to the size seen.

#include "core/regular_file.h"

#include <fcntl.h>
#include <glib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <optional>
#include <utility>

#include "core/file_stamp.h"
#include "core/open_file.h"
#include "core/path_error.h"
#include "core/translate.h"

namespace vermilion {

namespace {

// The REASON for a file of this type that is not to be read, or nothing for a regular file.
std::optional<std::string> refusal(mode_t mode) {
    if (S_ISREG(mode)) {
        return std::nullopt;
    }
    if (S_ISDIR(mode)) {
        return std::string(g_strerror(EISDIR));
    }
    return std::string(tr(RegularFile::kNotRegularReason));
}

} // namespace

RegularFile::~RegularFile() {
    if (fd_ >= 0) {
        ::close(fd_);
    }
}

// The stat before the open keeps a device's open routine from running; the fstat after it decides,
// since the path may name another file by then.
Status RegularFile::open(const std::string& path) {
    path_ = path;
    struct stat seen;
    if (::stat(path.c_str(), &seen) != 0) {
        return Status::err(read_error(path, g_strerror(errno)));
    }
    if (auto reason = refusal(seen.st_mode); reason.has_value()) {
        return Status::err(read_error(path, *reason));
    }

    const int fd = open_file(path.c_str(), O_RDONLY);
    if (fd < 0) {
        return Status::err(read_error(path, g_strerror(errno)));
    }

    struct stat st;
    if (::fstat(fd, &st) != 0) {
        const std::string reason = g_strerror(errno);
        ::close(fd);
        return Status::err(read_error(path, reason));
    }
    if (auto reason = refusal(st.st_mode); reason.has_value()) {
        ::close(fd);
        return Status::err(read_error(path, *reason));
    }

    if (st.st_size == 0) {
        // Bytes that were written since the fstat give the file its size at the second one.
        char byte = 0;
        const bool has_bytes = ::read(fd, &byte, 1) > 0;
        struct stat now {};
        if (has_bytes && ::fstat(fd, &now) == 0) {
            st = now;
        }
        if (has_bytes && (st.st_size == 0 || ::lseek(fd, 0, SEEK_SET) != 0)) {
            ::close(fd);
            return Status::err(read_error(path, tr(kNoSizeReason)));
        }
    }

    const int flags = ::fcntl(fd, F_GETFL);
    if (flags < 0 || ::fcntl(fd, F_SETFL, flags & ~O_NONBLOCK) != 0) {
        const std::string reason = g_strerror(errno);
        ::close(fd);
        return Status::err(read_error(path, reason));
    }

    fd_ = fd;
    size_ = st.st_size > 0 ? static_cast<std::uint64_t>(st.st_size) : 0;
    mtime_us_ = file_time_us(st.st_mtim.tv_sec, st.st_mtim.tv_nsec / 1000);
    changed_us_ = file_time_us(st.st_ctim.tv_sec, st.st_ctim.tv_nsec / 1000);
    mode_ = st.st_mode;
    several_names_ = st.st_nlink > 1;
    done_ = 0;
    return ok_status();
}

Result<std::size_t> RegularFile::read(char* buffer, std::size_t capacity) {
    if (fd_ < 0 || done_ >= size_ || capacity == 0) {
        return Result<std::size_t>::ok(0);
    }
    std::size_t want = capacity;
    if (size_ - done_ < want) {
        want = static_cast<std::size_t>(size_ - done_);
    }
    ssize_t n = -1;
    while (true) {
        n = ::read(fd_, buffer, want);
        if (n >= 0) {
            break;
        }
        if (errno != EINTR) {
            break;
        }
    }
    if (n < 0) {
        return Result<std::size_t>::err(read_error(path_, g_strerror(errno)));
    }
    done_ += static_cast<std::size_t>(n);
    return Result<std::size_t>::ok(static_cast<std::size_t>(n));
}

Result<std::string> RegularFile::read_all() {
    std::string text(static_cast<std::size_t>(size_ - done_), '\0');
    std::size_t have = 0;
    while (have < text.size()) {
        const Result<std::size_t> got = read(&text[have], text.size() - have);
        if (!got.is_ok()) {
            return Result<std::string>::err(got.error());
        }
        if (got.value() == 0) {
            break;
        }
        have += got.value();
    }
    text.resize(have);
    return Result<std::string>::ok(std::move(text));
}

bool RegularFile::changed_since_open() const {
    struct stat st {};
    return fd_ < 0 || ::fstat(fd_, &st) != 0 || static_cast<std::uint64_t>(st.st_size) != size_ ||
           file_time_us(st.st_mtim.tv_sec, st.st_mtim.tv_nsec / 1000) != mtime_us_ ||
           file_time_us(st.st_ctim.tv_sec, st.st_ctim.tv_nsec / 1000) != changed_us_;
}

} // namespace vermilion
