// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The start of an editor program: everything main() does, for the program a ProgramInfo names
// (ARCHITECTURE.md 7.12).

#pragma once

#include "core/recovery_store.h"

namespace vermilion::ui {

// What makes one editor program different from another. The strings are borrowed and must outlive
// run_program() (string literals do).
struct ProgramInfo {
    // The application ID: the name of the single instance, of the windows' icon and of the
    // desktop entry's file.
    const char* application_id = nullptr;
    // The program's recovery folder and the group of state.ini that holds its tabs and recent
    // files.
    RecoveryProgram program = RecoveryProgram::Light;
    // What --help and -h print.
    const char* usage = nullptr;
};

// Answers --help, -h and --version at once, before GTK starts (core/early_option.h); otherwise
// registers the resources, then runs the GtkApplication of `info` on the command line of this
// launch: an activation, files from the command line, or --diff. Returns main()'s exit status.
int run_program(const ProgramInfo& info, int argc, char** argv);

} // namespace vermilion::ui
