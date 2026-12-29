// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// save_file(): the new file beside the old one, what it takes over from it, and the way in place.

#include "core/file_save.h"

#include <fcntl.h>
#include <glib.h>
#include <sys/xattr.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string_view>
#include <vector>

#include "core/file_bytes.h"
#include "core/open_file.h"
#include "core/save_leftovers.h"
#include "core/translate.h"

namespace vermilion {

namespace {

// The largest file whose old bytes are kept in memory while it is written in place.
constexpr off_t kMostKept = off_t{1} << 30;
constexpr const char* kAccessList = "system.posix_acl_access";

class Descriptor {
public:
    explicit Descriptor(int fd) : fd_(fd) {}
    ~Descriptor() { close(); }
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;
    int get() const { return fd_; }
    bool ok() const { return fd_ >= 0; }
    // False when the close reports a write that failed (a network share, a quota).
    bool close() {
        const int fd = fd_;
        fd_ = -1;
        return fd < 0 || ::close(fd) == 0 || errno == EINTR;
    }

private:
    int fd_;
};

FileSaveResult failed(int error, bool harmed = false) {
    return FileSaveResult{FileSaveEnd::Failed, g_strerror(error), harmed};
}

// The names of the file's extended attributes; none where there is no such thing.
std::vector<std::string> attribute_names(int fd) {
    std::vector<std::string> names;
    const ssize_t size = ::flistxattr(fd, nullptr, 0);
    if (size <= 0) {
        return names;
    }
    std::vector<char> list(static_cast<std::size_t>(size));
    const ssize_t got = ::flistxattr(fd, list.data(), list.size());
    for (ssize_t at = 0; at < got;) {
        names.emplace_back(list.data() + at);
        at += static_cast<ssize_t>(names.back().size()) + 1;
    }
    return names;
}

bool begins(const std::string& name, std::string_view with) {
    return name.compare(0, with.size(), with) == 0;
}

// Gives the new file the old one's attributes. The access list and the person's own (user.) must
// come along; the rest belongs to the system, which gives the new file its own where it refuses.
// Capabilities go with the bytes they were given for.
bool copy_attributes(int from, int to) {
    bool has_list = false;
    for (const std::string& name : attribute_names(from)) {
        if (name == "security.capability") {
            continue;
        }
        const bool needed = begins(name, "user.") || begins(name, "system.");
        has_list = has_list || name == kAccessList;
        const ssize_t size = ::fgetxattr(from, name.c_str(), nullptr, 0);
        std::vector<char> value(size > 0 ? static_cast<std::size_t>(size) : 0);
        const bool read = size >= 0 && (size == 0 || ::fgetxattr(from, name.c_str(), value.data(),
                                                                 value.size()) == size);
        if ((!read || ::fsetxattr(to, name.c_str(), value.data(), value.size(), 0) != 0) &&
            needed) {
            return false;
        }
    }
    if (!has_list) {
        // One that the folder gives every new file.
        ::fremovexattr(to, kAccessList);
    }
    return true;
}

// Owner, group, permission bits and attributes of the old file. False when one of them cannot be
// kept.
bool take_over(int from, const struct stat& old, int to) {
    struct stat made {};
    if (::fstat(to, &made) != 0) {
        return false;
    }
    if ((made.st_uid != old.st_uid || made.st_gid != old.st_gid) &&
        ::fchown(to, old.st_uid, old.st_gid) != 0) {
        return false;
    }
    if (!copy_attributes(from, to)) {
        return false;
    }
    // After the access list: with one, the group's bits are its mask, as the old file's are.
    return ::fchmod(to, old.st_mode & 01777) == 0;
}

// Puts the folder's entry on the disk too. What cannot be done is not an error: the file is there.
void sync_folder(int folder) {
    const Descriptor fd(::openat(folder, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (fd.ok()) {
        sync_file(fd.get());
    }
}

// Whether the file system does not know what it was asked for: a file system in user space without
// the call answers ENOSYS, others say that they do not support it.
bool not_offered(int error) {
    return error == ENOSYS || error == EOPNOTSUPP || error == ENOTSUP;
}

// Whether the folder refuses new files, rather than the disk being full or broken.
bool folder_refuses(int error) {
    return error == EACCES || error == EPERM || error == EROFS || error == ENAMETOOLONG ||
           not_offered(error);
}

// Whether a new file cannot take the old one's place, though that can be written: the file is the
// place where something is mounted (one file given to a container), or belongs to a share that
// renames nothing, or nothing to a name that is taken (EEXIST; some call that an invalid argument).
// No other error says so: a full or a broken disk (ENOSPC, EDQUOT, EIO), a share that is gone
// (ESTALE, ENOTCONN) or a file that is (ENOENT) would take the old text with it.
bool rename_refused(int error) {
    return error == EBUSY || error == EXDEV || error == EPERM || error == EACCES ||
           error == EEXIST || error == EINVAL || not_offered(error);
}

// The space is asked for before a byte is changed, and the old bytes are kept until the new ones
// are on the disk. `readable` is false for a file that may only be written: then there is nothing
// to put back. Reading and asking take time with a large file, so the last look comes after both:
// what another program adds while the bytes themselves are written is all that can still be lost,
// since no system writes into a file only if it is as it was.
FileSaveResult write_in_place(int file, bool readable, bool can_ask, const struct stat& old,
                              const std::string& bytes) {
    std::string before;
    const bool kept = readable && old.st_size <= kMostKept;
    if (kept && !read_all(file, before)) {
        return failed(errno); // a disk that cannot give the old bytes is not trusted with the new
    }
    struct stat now {};
    const auto other_bytes = [&] {
        return ::fstat(file, &now) != 0 || now.st_size != old.st_size ||
               now.st_mtim.tv_sec != old.st_mtim.tv_sec ||
               now.st_mtim.tv_nsec != old.st_mtim.tv_nsec;
    };
    if (other_bytes()) {
        return FileSaveResult{FileSaveEnd::ChangedOnDisk, std::string(), false};
    }
    if (now.st_ctim.tv_sec != old.st_ctim.tv_sec || now.st_ctim.tv_nsec != old.st_ctim.tv_nsec) {
        return FileSaveResult{can_ask ? FileSaveEnd::Touched : FileSaveEnd::ChangedOnDisk,
                              std::string(), false};
    }
    if (!reserve_space(file, old, bytes.size())) {
        return failed(errno);
    }
    if (::fstat(file, &now) != 0 || now.st_size != old.st_size) { // reserving changes the times
        return FileSaveResult{FileSaveEnd::ChangedOnDisk, std::string(), false};
    }
    if (put_bytes(file, bytes)) {
        return FileSaveResult{FileSaveEnd::Written, std::string(), false};
    }
    const int error = errno;
    if (kept && put_back(file, before)) {
        return failed(error);
    }
    return failed(error, true);
}

// Removes the new file unless it has taken the place of the old one.
struct NewFile {
    int folder = -1; // borrowed
    std::string name;
    bool there = false;
    ~NewFile() {
        if (there) {
            ::unlinkat(folder, name.c_str(), 0);
        }
    }
};

// The folder, opened from the root on without going through a link: one on the way can have become
// a link since the path was looked up. -1 with errno, which is ENOTDIR for a link.
int open_without_links(const std::filesystem::path& path) {
    int folder = ::open("/", O_PATH | O_DIRECTORY | O_CLOEXEC);
    for (const std::filesystem::path& name : path.relative_path()) {
        if (folder < 0) {
            break;
        }
        const int inner =
            ::openat(folder, name.c_str(), O_PATH | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        const int error = errno;
        ::close(folder);
        folder = inner;
        errno = error;
    }
    return folder;
}

} // namespace

FileSaveResult save_file(const FileSave& save, const std::string& bytes) {
    const std::filesystem::path path(save.path);
    const std::string folder_path = path.parent_path().string();
    const std::string name = path.filename().string();
    // Everything goes by this one folder, whatever its path leads to from now on.
    const Descriptor folder(save.exact_place
                                ? open_without_links(folder_path)
                                : ::open(folder_path.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC));
    if (!folder.ok() && save.exact_place && errno == ENOTDIR) {
        return FileSaveResult{
            FileSaveEnd::Failed,
            fill(tr("The folder {path} has just been replaced"), {{"path", folder_path}}), false};
    }
    if (!folder.ok()) {
        return failed(errno);
    }
    struct stat old {};
    const bool exists = ::fstatat(folder.get(), name.c_str(), &old, AT_SYMLINK_NOFOLLOW) == 0;
    if (!exists && errno != ENOENT) {
        return failed(errno);
    }
    if (exists && !S_ISREG(old.st_mode)) {
        return FileSaveResult{FileSaveEnd::Failed,
                              S_ISDIR(old.st_mode)
                                  ? std::string(g_strerror(EISDIR))
                                  : fill(tr("{path} is not a regular file"), {{"path", save.path}}),
                              false};
    }
    // Without waiting: another program may put a pipe there now.
    Descriptor file(exists ? open_file_at(folder.get(), name.c_str(), O_RDWR | O_NOFOLLOW) : -1);
    int writable = file.get();
    // A file that may be written but not read (mode 0200), or a share that opens a file for one of
    // the two only.
    Descriptor blind(exists && !file.ok() && errno != ENOENT && errno != ELOOP
                         ? open_file_at(folder.get(), name.c_str(), O_WRONLY | O_NOFOLLOW)
                         : -1);
    if (exists && !file.ok()) {
        if (!blind.ok()) {
            return failed(errno);
        }
        writable = blind.get();
    }
    if (exists && (::fstat(writable, &old) != 0 || !S_ISREG(old.st_mode))) {
        return FileSaveResult{FileSaveEnd::ChangedOnDisk, std::string(), false};
    }
    if (exists && save.unchanged && !save.unchanged(old)) {
        return FileSaveResult{FileSaveEnd::ChangedOnDisk, std::string(), false};
    }
    if (exists && save.in_place) {
        look_for_save_leftovers(folder.get(), folder_path);
        return write_in_place(writable, file.ok(), save.unchanged != nullptr, old, bytes);
    }
    const FileSaveResult needs_in_place{FileSaveEnd::NeedsInPlace, std::string(), false};
    if (exists && old.st_nlink > 1) {
        return needs_in_place;
    }
    NewFile made{folder.get(), new_save_name()};
    // Private until it has the old file's mode; without an old file the umask has its say.
    Descriptor fresh(::openat(folder.get(), made.name.c_str(),
                              O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,
                              exists || save.mode ? 0600 : 0666));
    if (!fresh.ok()) {
        return exists && folder_refuses(errno) ? needs_in_place : failed(errno);
    }
    made.there = true;
    hold_save_file(fresh.get());
    if (exists) {
        if (!take_over(writable, old, fresh.get())) {
            return needs_in_place;
        }
        // Not open any more when the new file takes its place: a file system in user space (sshfs)
        // and NFS do not replace an open file, they give it another name first, and a connection
        // that breaks then leaves none under its own.
        file.close();
        blind.close();
    } else if (save.mode) {
        // Where the file system refuses, it stays private; the text matters more than the mode.
        static_cast<void>(::fchmod(fresh.get(), *save.mode & 01777));
    }
    if (!write_all(fresh.get(), bytes) || !sync_file(fresh.get()) || !fresh.close()) {
        return failed(errno);
    }
    // The last look: what another program wrote meanwhile is not written over.
    struct stat now {};
    const bool there = ::fstatat(folder.get(), name.c_str(), &now, AT_SYMLINK_NOFOLLOW) == 0;
    if (there && (!exists || now.st_ino != old.st_ino || now.st_dev != old.st_dev ||
                  now.st_size != old.st_size || now.st_mtim.tv_sec != old.st_mtim.tv_sec ||
                  now.st_mtim.tv_nsec != old.st_mtim.tv_nsec)) {
        return FileSaveResult{FileSaveEnd::ChangedOnDisk, std::string(), false};
    }
    // Its rights or its names, or its bytes with the old time put back: whoever can tell is asked.
    if (there &&
        (now.st_ctim.tv_sec != old.st_ctim.tv_sec || now.st_ctim.tv_nsec != old.st_ctim.tv_nsec)) {
        return FileSaveResult{save.unchanged ? FileSaveEnd::Touched : FileSaveEnd::ChangedOnDisk,
                              std::string(), false};
    }
    if (::renameat(folder.get(), made.name.c_str(), folder.get(), name.c_str()) != 0) {
        return exists && rename_refused(errno) ? needs_in_place : failed(errno);
    }
    made.there = false;
    sync_folder(folder.get());
    look_for_save_leftovers(folder.get(), folder_path);
    return FileSaveResult{FileSaveEnd::Written, std::string(), false};
}

} // namespace vermilion
