// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Names of files that mean something else in each process: /dev/stdin, /dev/fd/3, /proc/self/...

#pragma once

#include <optional>
#include <string>

#include "core/open_arguments.h"

namespace vermilion {

// Whether the absolute `path` is such a name, or a link to one. Another process that opens it gets
// a file of its own.
bool is_own_name(const std::string& path);

// What an is_own_name() is in this process.
struct OwnName {
    PathKind kind = PathKind::Missing;
    std::string path; // of a File: its name for everybody; empty when it has none (a deleted one)
};
OwnName look_at_own_name(const std::string& path);

} // namespace vermilion
