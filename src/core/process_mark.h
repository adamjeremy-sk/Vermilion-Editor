// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Names a running program, so that another one can tell later whether it still runs.

#pragma once

#include <string>
#include <string_view>

namespace vermilion {

// This process: the start of the system that it runs in, its number and the time of its own start,
// which together no other process ever has. One line without a line break; empty when the system
// does not tell.
std::string own_process_mark();

// Whether the process of a mark still runs, in this system. False for one of another computer (a
// home folder on a share) or of another start of this one, and for a text that is no mark.
bool process_runs(std::string_view mark);

} // namespace vermilion
