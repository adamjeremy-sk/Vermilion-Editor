// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A launch and the editor that runs already: finding it, and handing the arguments over.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vermilion::ui {

// Registers what `make` gives, as the program that runs or beside it, into `app`. A program that is
// just ending is still known by its name, but answers no more: then it is tried again until that is
// gone. When another one runs, `arguments` go to it, and the exit status comes back: this process
// is done. When that one ends before it has taken them, it all begins anew, so that the files open
// in the end, here if nobody else is left.
// Nothing when this is the program that runs now. 1 after a failure, which is told here.
std::optional<int> launch_elsewhere(GtkApplication*& app,
                                    const std::function<GtkApplication*()>& make,
                                    const std::vector<std::string>& arguments);

// Whether GLib says with `line`, on standard error, that the other program ended meanwhile.
bool says_it_ended(const std::string& line);

} // namespace vermilion::ui
