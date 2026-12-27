// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A file's whole text written again, keeping its mode and, when it is a symbolic link, the link.

#pragma once

#include <sys/stat.h>
#include <sys/types.h>

#include <cstdint>
#include <string>

#include "core/result.h"

namespace vermilion {

// The most symbolic links rewrite_file() follows from `path` to the file it writes.
inline constexpr int kMaxLinksFollowed = 40;

// The file that `path` leads to: `path` itself unless it is a symbolic link, else the end of its
// chain of links, whether that file exists or not (a relative link is read from the folder that
// holds it). The folder of a file found through a link is given without links and "..": what
// follows a linked folder's ".." is not where the text of the path says, and GFile goes by the
// text. An error when the links go round or pass kMaxLinksFollowed, when one cannot be read, or
// when the last one leads into a folder that is not there. An error too for a link that another
// user has put into a folder like /tmp (sticky, writable for everybody), which the kernel does not
// follow either: it could lead to any file of the person's.
Result<std::string> link_target(const std::string& path);

// The rule for that last error, for a link, the folder that holds it and the user who opens it.
bool link_is_planted(const struct stat& link, const struct stat& folder, uid_t user);

// Writes `contents` (any bytes, NUL included) as the whole text of the file at `path`, the way
// g_file_set_contents() does (a temporary file beside it, renamed over it), with two differences
// (LB-8):
// - When `path` is a symbolic link, the file it leads to (link_target) is written and the link
//   stays. A link whose file is missing makes that file.
// - A file that exists keeps its permission bits exactly (0600 stays 0600, and 0664 stays 0664
//   whatever the umask). A new file gets 0666 less the umask, as GIO gives it.
// An error (the message names the cause) when the links go round or pass kMaxLinksFollowed, when
// the file is anything but a regular file (a folder, a FIFO: nothing is written to it), or when
// the write or the mode fails; a failed write leaves the old file as it was.
Status rewrite_file(const std::string& path, const std::string& contents);

// How the file at a path stood at one moment (a link followed): which file, how long, when changed.
class FileMark {
public:
    // Taken before the file is read, so that a change during the reading counts as one after it.
    static FileMark of(const std::string& path);

    bool operator==(const FileMark& other) const;

private:
    bool exists_ = false;
    std::uint64_t device_ = 0;
    std::uint64_t inode_ = 0;
    std::int64_t size_ = 0;
    std::int64_t modified_ns_ = 0;
    std::int64_t changed_ns_ = 0;
};

// The most times that a file which others write too is read, changed and written anew.
inline constexpr int kMostRewrites = 20;

// For a file that other programs write too, read before and changed here: rewrite_file(), but only
// when the file still stands as `seen` in the moment before the new text takes its place. False:
// another program has written it, nothing is changed here, and it is to be read again.
Result<bool> rewrite_file_as_seen(const std::string& path, const std::string& contents,
                                  const FileMark& seen);

} // namespace vermilion
