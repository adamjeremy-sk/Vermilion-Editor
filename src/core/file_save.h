// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Writes a document's file: as a new file in the place of the old one, or, where that would lose
// something of the file, in place.

#pragma once

#include <sys/stat.h>

#include <functional>
#include <optional>
#include <string>

namespace vermilion {

enum class FileSaveEnd {
    Written,
    // The file cannot be replaced by a new one, because that would lose its owner, its group, its
    // access list or its other names, or because its folder takes no new file or keeps the old one
    // where it is. Nothing was written; FileSave::in_place writes into it.
    NeedsInPlace,
    ChangedOnDisk, // another program changed it: FileSave::unchanged said so; nothing was written
    Touched, // only its rights, its names or its attributes changed meanwhile: nothing was written,
             // and the save may begin anew with what the file is now
    Failed,  // `error` says why
};

struct FileSaveResult {
    FileSaveEnd end = FileSaveEnd::Failed;
    std::string error;
    // Failed only: the file may hold something else than before. Without it the file is untouched.
    bool harmed = false;
};

struct FileSave {
    std::string path; // absolute, and no symbolic link (link_target in core/file_rewrite.h)
    // `path` is what file_place() (core/file_place.h) has just given: a folder of it that has
    // become a link since then is refused.
    bool exact_place = false;
    // Write into the file that is there. The old bytes are put back when that fails half way.
    bool in_place = false;
    // The mode of a file that is not there: its mode when it was last seen. Without one it gets
    // 0666 less the umask.
    std::optional<mode_t> mode = std::nullopt;
    // Asked before anything is written, with what is at `path`. Without one every file is written
    // over, unless it changes during the save: a new file takes the old one's place only while that
    // is still the one that was asked about.
    std::function<bool(const struct stat&)> unchanged = nullptr;
};

// Writes `bytes` as the whole file. A file with one name in a folder that takes a new file is
// replaced: the new one, written and flushed to the disk first, takes its place in one step, so a
// save that fails, or a computer that stops, leaves the old file whole. It gets the old one's
// owner, group, permission bits (not set-user-ID and set-group-ID), access list and extended
// attributes. Anything but a regular file is refused. A new file that a killed save left in the
// folder goes at the first save into it (core/save_leftovers.h). It may block: for a worker thread.
FileSaveResult save_file(const FileSave& save, const std::string& bytes);

} // namespace vermilion
