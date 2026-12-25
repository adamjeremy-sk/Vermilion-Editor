// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Reads a file back right after a save and tells whether it holds what the save wrote (F1).

#pragma once

#include <string>

#include "core/file_stamp.h"
#include "core/text_format.h"

namespace vermilion {

// What reading a file back right after a save found.
struct SavedCheck {
    // False when the file could not be read back (it is missing, not a regular file, not
    // readable); `same` and `stamp` mean nothing then.
    bool readable = false;
    // The bytes are exactly those of the saved text in its format (core/text_codec.h): the file
    // holds what the save wrote, and nothing was written over it since.
    bool same = false;
    // They are not, but they are where those begin, as after a save that stopped half way; an empty
    // file counts too. Another program's text is none of that.
    bool cut_off = false;
    // The stamp of the bytes read back: the modified time fstat gave at the open, the number of
    // bytes and their hash.
    FileStamp stamp;
    unsigned mode = 0; // the file's type and permission bits (st_mode)
};

// Reads the file at `path` back through RegularFile (core/regular_file.h: a FIFO, a device or a
// folder is refused, and the read ends at the size fstat gave), hashes its bytes and compares them
// with bytes_for_file(text, format). `text` is UTF-8, as the editor holds it. Blocks the calling
// thread: call it from a worker thread.
SavedCheck check_saved_file(const std::string& path, const std::string& text,
                            const TextFormat& format);

} // namespace vermilion
