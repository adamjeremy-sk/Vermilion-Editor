// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The one answer to "is this file as it was?".

#include "core/file_stamp.h"

namespace vermilion {

FileMatch match(const FileVersion& known, const FileVersion& now) {
    if (known.mtime_us != now.mtime_us || (known.size && now.size && *known.size != *now.size)) {
        return FileMatch::Other;
    }
    if (known.changed_us != 0 && now.changed_us != 0 && known.changed_us != now.changed_us) {
        return FileMatch::Unsure;
    }
    return FileMatch::Same;
}

FileMatch match(const FileStamp& known, const DiskState& disk) {
    const FileMatch found = match(version_of(known), version_of(disk));
    return found == FileMatch::Same && known.fresh ? FileMatch::Unsure : found;
}

FileStamp stamp_of(const FileVersion& version, std::optional<std::uint64_t> hash,
                   std::int64_t now_us) {
    constexpr std::int64_t kCoarsestUs = 2000000; // FAT counts in steps of two seconds
    FileStamp stamp;
    stamp.mtime_us = version.mtime_us;
    stamp.changed_us = version.changed_us;
    stamp.size = version.size.value_or(0);
    stamp.hash = hash;
    const std::int64_t last_us = std::max(version.mtime_us, version.changed_us);
    stamp.fresh = last_us > now_us - kCoarsestUs && last_us < now_us + kCoarsestUs;
    return stamp;
}

FileVersion version_of(const FileStamp& stamp) {
    if (stamp.time_only && stamp.changed_us == 0) {
        return FileVersion(stamp.mtime_us);
    }
    FileVersion version(stamp.mtime_us, stamp.changed_us, stamp.size);
    if (stamp.hash) {
        version.content = KeptHash{process_hash_key().key, *stamp.hash};
    }
    return version;
}

FileVersion version_of(const DiskState& disk) {
    return FileVersion(disk.mtime_us, disk.changed_us, disk.size);
}

} // namespace vermilion
