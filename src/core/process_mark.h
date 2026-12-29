// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Names a running program, so that another one can tell later whether it still runs.

#pragma once

#include <string>
#include <string_view>

namespace vermilion {

// This process: the start of the system that it runs in, its number, the time of its own start and
// the space that the number counts in (a sandbox has one of its own), which together no other
// process ever has. One line without a line break; empty when the system does not tell.
std::string own_process_mark();

// Whether the process of a mark may still run. False when it is known to have ended: nothing has
// its number and start, or the system has been started anew since; and for one of another computer
// (a home folder on a share), which cannot be asked, and for a text that is no mark. True for one
// whose number counts in another space than ours, since the system was started: it cannot be seen
// from here, and what it holds must not be taken from it while it may live.
bool process_may_run(std::string_view mark);

} // namespace vermilion
