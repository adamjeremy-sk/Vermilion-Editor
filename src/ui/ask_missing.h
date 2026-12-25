// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The questions about files that do not exist, asked by the command itself before anything opens.

#pragma once

#include <string>
#include <vector>

namespace vermilion::ui {

// What is left of a launch once its questions are answered.
struct AskedLaunch {
    // The arguments to go on with, the program's name first.
    std::vector<std::string> arguments;
    // No name is left: every one was declined, or could not be created. The command ends.
    bool ends = false;
    // One could not be created, which the terminal has said.
    bool failed = false;
};

// Asks on the terminal of this process about every file name of its arguments that does not exist,
// and creates the file on a yes. Without such a name, for --diff, without a display, and when
// standard input or output is no terminal or this process is in its background, nothing is asked
// and the arguments come back as they are. Call it before the application exists: it runs the
// default main context meanwhile.
//
// Until 0.9.0 the editor that was running already read the answer from the other command's
// terminal. The system stopped it for that when it was itself a job of that terminal, and after a
// Ctrl+C it went on reading what was typed there next.
AskedLaunch ask_about_missing(int argc, const char* const* argv);

} // namespace vermilion::ui
