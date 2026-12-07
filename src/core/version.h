// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Version string of Vermilion Editor.

#pragma once

#include <string>

namespace vermilion {

// The version of this build, such as "0.1.0" or "0.1.0~rc1": project(VERSION) and
// VERMILION_VERSION_SUFFIX of the top CMakeLists.txt (M2.9b), never written by hand.
const char* version();

// What --version prints, without a newline: "Vermilion Editor " and version().
std::string version_line();

} // namespace vermilion
