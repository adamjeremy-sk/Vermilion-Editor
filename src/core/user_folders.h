// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The person's own folders as the environment names them.

#pragma once

namespace vermilion {

// Takes XDG_CONFIG_HOME, XDG_STATE_HOME, XDG_DATA_HOME, XDG_CACHE_HOME, XDG_RUNTIME_DIR and HOME
// out of the environment where they hold no absolute path ("~/.local/state" that nobody expanded,
// "state"): the XDG specification has such a one ignored, and GLib, which gives the program and GTK
// these folders, does not. The usual folder counts then, the same one from wherever the program is
// started. To be called before anything asks GLib for a folder, and before there is a second
// thread.
void ignore_relative_folders();

} // namespace vermilion
