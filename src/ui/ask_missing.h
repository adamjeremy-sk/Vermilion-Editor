// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The questions about files that do not exist, asked by the command itself before anything opens.

#pragma once

#include <functional>
#include <string>
#include <vector>

namespace vermilion::ui {

// What is left of a launch once its questions are answered.
struct AskedLaunch {
    // The arguments to go on with, the program's name first.
    std::vector<std::string> arguments;
    // No name is left: every one was declined, or could not be created. The command ends.
    bool ends = false;
    // One could not be created, or no window can come, which the terminal has said.
    bool failed = false;
};

// Asks on the terminal of this process about every file name of its arguments that does not exist,
// and creates the file on a yes. Without such a name, for --diff, and when standard input or output
// is no terminal or this process is in its background, nothing is asked and the arguments come back
// as they are. When `can_show`, asked only when there is something to ask about, says that no
// window can come, the terminal says so and the command ends: no file is created for one. Call it
// before the application exists: it runs the default main context meanwhile.
//
// Until 0.9.0 the editor that was running already read the answer from the other command's
// terminal. The system stopped it for that when it was itself a job of that terminal, and after a
// Ctrl+C it went on reading what was typed there next.
AskedLaunch ask_about_missing(int argc, const char* const* argv,
                              const std::function<bool()>& can_show);

// Whether a file opened now gets a window: in the editor of this application ID that runs already
// (a plain ssh reaches it over the session's bus), or in one that this process starts. Starts GTK
// for the second. A DISPLAY that no longer answers is none.
bool can_show_window(const std::string& application_id);

} // namespace vermilion::ui
