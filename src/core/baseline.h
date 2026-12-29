// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A document's baseline (its file's path and stamp) and the check a save makes against the disk.

#pragma once

#include <optional>
#include <string>

#include "core/file_stamp.h"

namespace vermilion {

// What a file document remembers about its file: where it is and its stamp (time, size and hash)
// as they were when the text and the file were last equal (after a load or an own save). A document
// rebuilt from a recovery copy has a time-only stamp (see FileStamp). The page
// checks the baseline itself before a save, and save_file() once more.
struct Baseline {
    std::string path; // the file's local path
    FileStamp stamp;
    // The text is made from this version: it was read, merged or written. Or else it is only the
    // one that the person chose to write over, whose changes the text does not have.
    bool made_from = true;
};

// True when a save to save_path must first look at the file: there is a baseline, the save goes to
// the baseline's own file (the same path text) and it is not a Save Anyway (overwrite_changes). A
// save to another path (Save As) is checked by nobody: the baseline says nothing about that file.
bool needs_baseline_check(const std::optional<Baseline>& baseline, const std::string& save_path,
                          bool overwrite_changes);

// Whether the file on disk is as the baseline knows it. A file that is gone is not a change (a save
// writes it again). Where it is unsure the bytes tell, by the stamp's hash; without one it counts
// as changed.
FileMatch match(const Baseline& baseline, const DiskState& disk);

} // namespace vermilion
