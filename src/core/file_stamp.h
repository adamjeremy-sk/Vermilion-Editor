// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A document's record of its file (the baseline) and what a look at the file on disk returns.

#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

#include "core/hash_key.h"

namespace vermilion {

// A file's modified time in microseconds since the Unix epoch (UTC), from the seconds and the
// microseconds the system gives. The seconds are first held between -9,000,000,000,000 and
// 9,000,000,000,000 (about 285,000 years either way): an archive can give a file a time so far off
// that its microseconds do not fit in 64 bits (LB-30). Every look at a file's time goes through
// here, so that two looks at the same file agree.
constexpr std::int64_t file_time_us(std::int64_t seconds, std::int64_t microseconds) {
    constexpr std::int64_t kLimit = 9000000000000;
    return std::clamp(seconds, -kLimit, kLimit) * 1000000 + microseconds;
}

// The hash of a file's bytes for another process, a later one: a hash means something only with the
// key it was made with, which is new at every start. Only for a recovery copy, which nobody else
// can read.
struct KeptHash {
    HashKey key;
    std::uint64_t hash = 0;
};

// What the system says of a file without reading it. No program can set `changed_us`: it is the
// time of the last change to the file or to what is known of it (st_ctime), its name and rights
// too.
struct FileVersion {
    std::int64_t mtime_us = 0;
    std::int64_t changed_us = 0; // 0 when it is not known
    std::optional<std::uint64_t> size;
    std::optional<KeptHash> content; // of a version that was read; no part of match() and ==

    FileVersion() = default;
    FileVersion(std::int64_t modified_us) : mtime_us(modified_us) {} // only its time is known
    FileVersion(std::int64_t modified_us, std::int64_t last_us, std::uint64_t bytes)
        : mtime_us(modified_us), changed_us(last_us), size(bytes) {}

    friend bool operator==(const FileVersion& a, const FileVersion& b) {
        return a.mtime_us == b.mtime_us && a.changed_us == b.changed_us && a.size == b.size;
    }
};

// The version of its file that a recovery copy names: the one that the next save may write over.
struct CopyVersion : FileVersion {
    bool made_from = false; // Baseline::made_from; no when it is not known

    using FileVersion::FileVersion;
    CopyVersion(const FileVersion& version, bool from) : FileVersion(version), made_from(from) {}

    friend bool operator==(const CopyVersion& a, const CopyVersion& b) {
        return static_cast<const FileVersion&>(a) == static_cast<const FileVersion&>(b) &&
               a.made_from == b.made_from;
    }
};

// What a document remembers about its file after every load, reload and own save. The time is in
// microseconds since the Unix epoch (UTC), as everywhere else in the program.
struct FileStamp {
    std::int64_t mtime_us = 0;
    std::uint64_t size = 0;
    std::optional<std::uint64_t> hash; // the hash of the file's bytes; empty until it is known

    // A document restored by crash recovery knows its file as the copy's header does: no hash, and
    // the size only when `changed_us` is known too (older copies have the time alone).
    bool time_only = false;

    std::int64_t changed_us = 0; // FileVersion::changed_us
    // The file had only just changed when it was read: a disk that counts whole seconds, or a
    // system that counts in ticks, gives a change right after it the same times.
    bool fresh = false;
};

// What looking at the file on disk returns: no content, only its state.
struct DiskState {
    bool exists = false;
    std::int64_t mtime_us = 0;
    std::uint64_t size = 0;
    unsigned mode = 0; // its type and permission bits (st_mode); 0 when nobody asked
    std::int64_t changed_us = 0;
};

// Whether a file is as it was. Every such question goes through match(): the watch, a save, a
// close, the question after a crash, Compare.
enum class FileMatch {
    Same,
    Unsure, // the time and size are the same, but something was done to the file: its bytes tell
    Other,
};
FileMatch match(const FileVersion& known, const FileVersion& now);
FileMatch match(const FileStamp& known, const DiskState& disk);

// The stamp of a file whose bytes have just been read; `now_us` is the time then.
FileStamp stamp_of(const FileVersion& version, std::optional<std::uint64_t> hash,
                   std::int64_t now_us);
FileVersion version_of(const FileStamp& stamp);
FileVersion version_of(const DiskState& disk);

} // namespace vermilion
