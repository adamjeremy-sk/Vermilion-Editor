// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// check_saved_file: read the file back, hash it and compare it with the bytes of the saved text.

#include "core/saved_check.h"

#include <cstddef>
#include <vector>

#include <glib.h>

#include "core/file_hash.h"
#include "core/regular_file.h"
#include "core/result.h"
#include "core/text_codec.h"

namespace vermilion {

namespace {

constexpr std::size_t kBlockSize = 64 * 1024;

} // namespace

// The bytes are read whole: the save just wrote them, so they fit in memory as the text does.
SavedCheck check_saved_file(const std::string& path, const std::string& text,
                            const TextFormat& format) {
    SavedCheck check;
    RegularFile file;
    Status opened = file.open(path);
    if (!opened) {
        return check;
    }
    const std::int64_t opened_us = g_get_real_time();
    std::vector<char> block(kBlockSize);
    std::string bytes;
    bytes.reserve(file.size());
    for (;;) {
        Result<std::size_t> n = file.read(block.data(), block.size());
        if (!n) {
            return check;
        }
        if (n.value() == 0) {
            break;
        }
        bytes.append(block.data(), n.value());
    }
    check.readable = true;
    check.stamp = stamp_of(FileVersion(file.mtime_us(), file.version().changed_us, bytes.size()),
                           hash_bytes(bytes.data(), bytes.size()), opened_us);
    check.mode = file.mode();
    const Result<std::string> written = bytes_for_file(text, format);
    check.same = written && written.value() == bytes;
    check.cut_off = written && !check.same && written.value().compare(0, bytes.size(), bytes) == 0;
    return check;
}

} // namespace vermilion
