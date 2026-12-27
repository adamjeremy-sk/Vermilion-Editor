// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The folder for language files of one's own, which is read only when the settings say so.

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "core/language_list.h"

namespace vermilion {

// The most that is taken: from one file (the largest of the program's own has 91,000 bytes), and
// files altogether.
inline constexpr std::size_t kLargestLanguageFile = 500000;
inline constexpr std::size_t kMostLanguageFiles = 100;

// $XDG_CONFIG_HOME/vermilion/languages.
std::string language_folder_path();

struct LanguageFolder {
    std::vector<LanguageFile> files; // by their names
    std::vector<LanguageRefusal> refused;
};

// The files of `folder` whose names end in ".lang", unless they are hidden. None when there is no
// such folder. Nothing but a regular file is opened (core/regular_file.h).
LanguageFolder read_language_folder(const std::string& folder);

} // namespace vermilion
