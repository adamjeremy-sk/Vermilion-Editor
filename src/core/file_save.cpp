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
#include <cstring>
#include <filesystem>
#include <memory>
#include <string_view>
#include <vector>

#include "core/save_watch.h"
#include "core/translate.h"

namespace vermilion {

namespace {

constexpr std::size_t kReadBlock = 256 * 1024;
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

bool sync(int fd) {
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
void sync_folder(const std::string& folder) {
    const Descriptor fd(::open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (fd.ok()) {
        sync(fd.get());
    }
}

// Whether the folder refuses new files, rather than the disk being full or broken.
bool folder_refuses(int error) {
    return error == EACCES || error == EPERM || error == EROFS || error == ENAMETOOLONG;
}

// Whether a new file cannot take the old one's place, though that can be written: the file is the
// place where something is mounted (one file given to a container), or belongs to a share that
// renames nothing.
bool rename_refused(int error) {
    return error == EBUSY || error == EXDEV || error == EPERM || error == EACCES;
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

bool put(int fd, std::string_view bytes) {
    return write_all(fd, bytes) && ::ftruncate(fd, static_cast<off_t>(bytes.size())) == 0 &&
           sync(fd);
}

// The space is asked for before a byte is changed, and the old bytes are kept until the new ones
// are on the disk. `readable` is false for a file that may only be written: then there is nothing
// to put back.
FileSaveResult write_in_place(int file, bool readable, const struct stat& old,
                              const std::string& bytes) {
    std::string before;
    const bool kept = readable && old.st_size <= kMostKept;
    if (kept && !read_all(file, before)) {
        return failed(errno); // a disk that cannot give the old bytes is not trusted with the new
    }
    if (static_cast<off_t>(bytes.size()) > old.st_size &&
        ::fallocate(file, FALLOC_FL_KEEP_SIZE, 0, static_cast<off_t>(bytes.size())) != 0 &&
        (errno == ENOSPC || errno == EDQUOT || errno == EFBIG)) {
        return failed(errno);
    }
    if (put(file, bytes)) {
        return FileSaveResult{FileSaveEnd::Written, std::string(), false};
    }
    const int error = errno;
    if (kept && put(file, before)) {
        return failed(error);
    }
    FileSaveResult result = failed(error, true);
    result.error =
        fill(tr("{reason}. The file may be incomplete now."), {{"reason", result.error}});
    return result;
}

// Removes the new file unless it has taken the place of the old one.
struct NewFile {
    std::string path;
    bool there = false;
    ~NewFile() {
        if (there) {
            ::unlink(path.c_str());
        }
    }
};

FileSaveResult write_file(const FileSave& save, const std::string& bytes) {
    struct stat old {};
    const bool exists = ::lstat(save.path.c_str(), &old) == 0;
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
    const Descriptor file(
        exists ? ::open(save.path.c_str(), O_RDWR | O_CLOEXEC | O_NOCTTY | O_NONBLOCK | O_NOFOLLOW)
               : -1);
    int writable = file.get();
    // A file that may be written but not read (mode 0200), or a share that opens a file for one of
    // the two only.
    const Descriptor blind(
        exists && !file.ok() && errno != ENOENT && errno != ELOOP
            ? ::open(save.path.c_str(), O_WRONLY | O_CLOEXEC | O_NOCTTY | O_NONBLOCK | O_NOFOLLOW)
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
        return write_in_place(writable, file.ok(), old, bytes);
    }
    const FileSaveResult needs_in_place{FileSaveEnd::NeedsInPlace, std::string(), false};
    if (exists && old.st_nlink > 1) {
        return needs_in_place;
    }
    const std::string folder = std::filesystem::path(save.path).parent_path().string();
    const std::unique_ptr<char, decltype(&g_free)> random(g_uuid_string_random(), &g_free);
    NewFile made{folder + "/.vermilion-" + random.get()};
    // Private until it has the old file's mode; without an old file the umask has its say.
    Descriptor fresh(::open(made.path.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW,
                            exists || save.mode ? 0600 : 0666));
    if (!fresh.ok()) {
        return exists && folder_refuses(errno) ? needs_in_place : failed(errno);
    }
    made.there = true;
    if (exists) {
        if (!take_over(writable, old, fresh.get())) {
            return needs_in_place;
        }
    } else if (save.mode && ::fchmod(fresh.get(), *save.mode & 01777) != 0) {
        return failed(errno);
    }
    if (!write_all(fresh.get(), bytes) || !sync(fresh.get()) || !fresh.close()) {
        return failed(errno);
    }
    // The last look: what another program wrote meanwhile is not written over.
    struct stat now {};
    const bool there = ::lstat(save.path.c_str(), &now) == 0;
    if (there &&
        (!exists || (now.st_ino != old.st_ino || now.st_dev != old.st_dev ||
                     now.st_size != old.st_size || now.st_mtim.tv_sec != old.st_mtim.tv_sec ||
                     now.st_mtim.tv_nsec != old.st_mtim.tv_nsec))) {
        return FileSaveResult{FileSaveEnd::ChangedOnDisk, std::string(), false};
    }
    if (::rename(made.path.c_str(), save.path.c_str()) != 0) {
        return exists && rename_refused(errno) ? needs_in_place : failed(errno);
    }
    made.there = false;
    sync_folder(folder);
    return FileSaveResult{FileSaveEnd::Written, std::string(), false};
}

} // namespace

FileSaveResult save_file(const FileSave& save, const std::string& bytes) {
    SaveUnderWay under_way;
    FileSaveResult result = write_file(save, bytes);
    if (result.end != FileSaveEnd::Written) {
        under_way.not_written();
    }
    return result;
}

} // namespace vermilion
