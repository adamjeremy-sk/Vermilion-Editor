// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Implementation of rewrite_file(): the links followed, the text written, the mode kept.

#include "core/file_rewrite.h"

#include <fcntl.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>

#include "core/file_hash.h"
#include "core/path_error.h"
#include "core/regular_file.h"
#include "core/translate.h"

namespace vermilion {
namespace {

namespace fs = std::filesystem;

// Ubuntu's kernel does not follow a link that another user has put into a folder where everybody
// may write and nobody may remove the others' files (/tmp), unless the folder is that user's
// (fs.protected_symlinks). Here the link is read and its end opened by name, which the kernel does
// not see, so the same rule is kept by hand, also where it is switched off.
bool planted(const fs::path& link) {
    struct stat own {};
    struct stat folder {};
    if (::lstat(link.c_str(), &own) != 0 || ::stat(link.parent_path().c_str(), &folder) != 0) {
        return false;
    }
    return link_is_planted(own, folder, ::geteuid());
}

} // namespace

bool link_is_planted(const struct stat& link, const struct stat& folder, uid_t user) {
    return (folder.st_mode & (S_ISVTX | S_IWOTH)) == (S_ISVTX | S_IWOTH) && link.st_uid != user &&
           link.st_uid != folder.st_uid;
}

Result<std::string> link_target(const std::string& path) {
    std::error_code ec;
    fs::path target(path);
    int followed = 0;
    while (true) {
        const fs::file_status status = fs::symlink_status(target, ec);
        if (!fs::is_symlink(status)) {
            return Result<std::string>::ok(target.string());
        }
        if (followed == kMaxLinksFollowed) {
            return Result<std::string>::err(
                Error{fill(tr("Too many levels of symbolic links: {path}"), {{"path", path}})});
        }
        if (planted(target)) {
            return Result<std::string>::err(
                Error{fill(tr("{path} is a link that another user has put into a shared folder"),
                           {{"path", target.string()}})});
        }
        const fs::path link = fs::read_symlink(target, ec);
        if (ec) {
            return Result<std::string>::err(
                Error{fill(tr("Could not read the link {path}: {reason}"),
                           {{"path", target.string()}, {"reason", ec.message()}})});
        }
        ec.clear();
        const fs::path next = link.is_absolute() ? link : target.parent_path() / link;
        const fs::path folder = fs::canonical(next.parent_path(), ec);
        if (ec) {
            return Result<std::string>::err(
                Error{fill(tr("Could not find the folder of {path}: {reason}"),
                           {{"path", next.string()}, {"reason", ec.message()}})});
        }
        target = folder / next.filename();
        ++followed;
    }
}

namespace {

// Writes the text into a file of its own beside `target`, and gives it the name when `seen` still
// holds. The text is on the disk before that (G_FILE_SET_CONTENTS_CONSISTENT).
Result<bool> replace_as_seen(const std::string& target, const std::string& contents, int mode,
                             bool keep_mode, const FileMark& seen) {
    std::string beside = target + ".XXXXXX";
    const int made = g_mkstemp_full(beside.data(), O_RDWR | O_CLOEXEC, 0600);
    if (made == -1) {
        return Result<bool>::err(Error{g_strerror(errno)});
    }
    ::close(made);
    g_autoptr(GError) failure = nullptr;
    if (!g_file_set_contents_full(beside.c_str(), contents.data(),
                                  static_cast<gssize>(contents.size()),
                                  G_FILE_SET_CONTENTS_CONSISTENT, mode, &failure)) {
        ::unlink(beside.c_str());
        return Result<bool>::err(Error{failure->message});
    }
    // Its rights before its name: nothing is left that can fail once it is in its place.
    if (keep_mode && ::chmod(beside.c_str(), static_cast<mode_t>(mode)) != 0) {
        const std::string reason = g_strerror(errno);
        ::unlink(beside.c_str());
        return Result<bool>::err(Error{fill(tr("Could not keep the mode of {path}: {reason}"),
                                            {{"path", target}, {"reason", reason}})});
    }
    bool as_seen = FileMark::of(target) == seen;
    if (as_seen && keep_mode) {
        // The two change places in one step, and what stood there is looked at again: a file that
        // came in this very moment goes back.
        if (::renameat2(AT_FDCWD, beside.c_str(), AT_FDCWD, target.c_str(), RENAME_EXCHANGE) == 0) {
            as_seen = FileMark::of(beside) == seen;
            if (!as_seen && ::renameat2(AT_FDCWD, beside.c_str(), AT_FDCWD, target.c_str(),
                                        RENAME_EXCHANGE) != 0) {
                return Result<bool>::ok(true); // theirs stays beside it: it is never deleted
            }
            ::unlink(beside.c_str());
            return Result<bool>::ok(as_seen);
        }
    }
    if (as_seen && !keep_mode) { // there was no file: one that came in this very moment stays
        if (::renameat2(AT_FDCWD, beside.c_str(), AT_FDCWD, target.c_str(), RENAME_NOREPLACE) ==
            0) {
            return Result<bool>::ok(true);
        }
        as_seen = errno != EEXIST;
    }
    if (as_seen && ::rename(beside.c_str(), target.c_str()) == 0) {
        return Result<bool>::ok(true);
    }
    const int reason = errno;
    ::unlink(beside.c_str());
    return as_seen ? Result<bool>::err(Error{g_strerror(reason)}) : Result<bool>::ok(false);
}

Result<bool> replace_in_any_case(const std::string& target, const std::string& contents, int mode) {
    g_autoptr(GError) failure = nullptr;
    const GFileSetContentsFlags flags = static_cast<GFileSetContentsFlags>(
        G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_ONLY_EXISTING);
    if (!g_file_set_contents_full(target.c_str(), contents.data(),
                                  static_cast<gssize>(contents.size()), flags, mode, &failure)) {
        return Result<bool>::err(Error{failure->message});
    }
    return Result<bool>::ok(true);
}

Result<bool> rewrite(const std::string& path, const std::string& contents, const FileMark* seen) {
    std::error_code ec;
    Result<std::string> found = link_target(path);
    if (!found) {
        return Result<bool>::err(found.error());
    }
    const fs::path target = std::move(found).value();
    const fs::file_status status = fs::symlink_status(target, ec);
    const bool exists = status.type() != fs::file_type::not_found;
    if (exists && ec) {
        return Result<bool>::err(read_error(target.string(), ec.message()));
    }
    if (exists && !fs::is_regular_file(status)) {
        return Result<bool>::err(
            Error{fill(tr("{path} is not a regular file"), {{"path", target.string()}})});
    }
    const fs::perms kept = status.permissions() & fs::perms::all;
    const int mode = exists ? static_cast<int>(kept) : 0666;
    Result<bool> replaced = seen != nullptr
                                ? replace_as_seen(target.string(), contents, mode, exists, *seen)
                                : replace_in_any_case(target.string(), contents, mode);
    if (!replaced || !replaced.value()) {
        return replaced;
    }
    if (exists && seen == nullptr) {
        // The temporary file was made with `mode` less the umask, so the bits are set back.
        fs::permissions(target, kept, fs::perm_options::replace, ec);
        if (ec) {
            return Result<bool>::err(
                Error{fill(tr("Could not keep the mode of {path}: {reason}"),
                           {{"path", target.string()}, {"reason", ec.message()}})});
        }
    }
    return Result<bool>::ok(true);
}

} // namespace

// The lock is on the folder: the file itself is another one after each write.
FileTurn::FileTurn(const std::string& path) {
    const Result<std::string> target = link_target(path);
    const std::string folder = fs::path(target ? target.value() : path).parent_path().string();
    if (g_mkdir_with_parents(folder.c_str(), 0700) != 0) {
        return;
    }
    folder_ = ::open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    constexpr int kTries = 1000;
    constexpr gulong kPauseUs = 2000;
    for (int i = 0; folder_ != -1 && i < kTries; ++i) {
        if (::flock(folder_, LOCK_EX | LOCK_NB) == 0 || errno != EWOULDBLOCK) {
            return;
        }
        g_usleep(kPauseUs);
    }
}

FileTurn::~FileTurn() {
    if (folder_ != -1) {
        ::close(folder_); // the lock goes with it
    }
}

Status rewrite_file(const std::string& path, const std::string& contents) {
    const Result<bool> written = rewrite(path, contents, nullptr);
    return written ? ok_status() : Status::err(written.error());
}

Result<bool> rewrite_file_as_seen(const std::string& path, const std::string& contents,
                                  const FileMark& seen) {
    return rewrite(path, contents, &seen);
}

FileMark FileMark::of(const std::string& path) {
    FileMark mark;
    RegularFile file;
    if (!file.open(path).is_ok()) {
        struct stat now {};
        const bool missing = ::stat(path.c_str(), &now) != 0 && errno == ENOENT;
        mark.state_ = missing ? State::Missing : State::Unreadable;
        return mark;
    }
    StreamHasher hasher;
    std::vector<char> block(std::size_t{64} * 1024);
    for (;;) {
        const Result<std::size_t> got = file.read(block.data(), block.size());
        if (!got.is_ok()) {
            mark.state_ = State::Unreadable;
            return mark;
        }
        if (got.value() == 0) {
            break;
        }
        hasher.update(block.data(), got.value());
        mark.size_ += got.value();
    }
    mark.state_ = State::Read;
    mark.hash_ = hasher.digest();
    return mark;
}

bool FileMark::operator==(const FileMark& other) const {
    return state_ == other.state_ && size_ == other.size_ && hash_ == other.hash_;
}

} // namespace vermilion
