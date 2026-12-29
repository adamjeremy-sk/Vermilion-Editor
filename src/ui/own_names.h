// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The files of a launch whose names only this process understands, such as /dev/stdin.

#pragma once

#include "ui/ask_missing.h"

namespace vermilion::ui {

// Puts the name that everybody can open in the place of each (core/own_name.h): the editor that
// runs already is another process, and would open its own /dev/stdin. One that has no such name (a
// pipe, a file that is deleted) is refused on this terminal; the command ends when no file is left,
// and always with --diff, which needs both. Without such a name the arguments come back as they
// are. Before ask_about_missing().
AskedLaunch without_own_names(int argc, const char* const* argv);

} // namespace vermilion::ui
