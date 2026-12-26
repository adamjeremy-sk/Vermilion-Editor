// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The new file that a save writes beside the old one: its name, and those that a killed save left.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace vermilion {

// A file of this age that nobody holds is of a save that was killed. One that another computer is
// writing on a share, where the lock is not seen from here, is younger.
inline constexpr std::int64_t kLeftoverAgeS = 600;

// A new name, ".vermilion-" and a random UUID; and whether a name is one of those.
std::string new_save_name();
bool is_save_name(std::string_view name);

// Says that the file is being written: for the descriptor's life. No error where a file system has
// no locks.
void hold_save_file(int fd);

// Removes the files of killed saves from the folder: regular files of the person's own with such a
// name that nobody holds and that are kLeftoverAgeS old by `now_s` (Unix time). `removed` says how
// many, `young` whether one that is not that old yet is still there. It may block: for a worker
// thread.
struct SaveLeftovers {
    std::size_t removed = 0;
    bool young = false;
};
SaveLeftovers remove_save_leftovers(int folder, std::int64_t now_s);

// The same at a save into this folder, until the program has found none that it has to look at
// again.
void look_for_save_leftovers(int folder, const std::string& path);

} // namespace vermilion
