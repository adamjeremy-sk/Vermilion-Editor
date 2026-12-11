// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A file's whole text written again, keeping its mode and, when it is a symbolic link, the link.

#pragma once

#include <string>

#include "core/result.h"

namespace vermilion {

// The most symbolic links rewrite_file() follows from `path` to the file it writes.
inline constexpr int kMaxLinksFollowed = 40;

// Writes `contents` (any bytes, NUL included) as the whole text of the file at `path`, the way
// g_file_set_contents() does (a temporary file beside it, renamed over it), with two differences
// (LB-8):
// - When `path` is a symbolic link, the file it leads to is written and the link stays. A chain of
//   links is followed, at most kMaxLinksFollowed of them; a relative link is read from the folder
//   that holds it. A link whose file is missing makes that file.
// - A file that exists keeps its permission bits exactly (0600 stays 0600, and 0664 stays 0664
//   whatever the umask). A new file gets 0666 less the umask, as GIO gives it.
// An error (the message names the cause) when the links go round or pass kMaxLinksFollowed, when
// the file is anything but a regular file (a folder, a FIFO: nothing is written to it), or when
// the write or the mode fails; a failed write leaves the old file as it was.
Status rewrite_file(const std::string& path, const std::string& contents);

} // namespace vermilion
