// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Forgets the variables that name a folder by a relative path.

#include "core/user_folders.h"

#include <glib.h>

#include <initializer_list>

namespace vermilion {

void ignore_relative_folders() {
    for (const char* name : {"XDG_CONFIG_HOME", "XDG_STATE_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME",
                             "XDG_RUNTIME_DIR", "HOME"}) {
        const char* folder = g_getenv(name); // borrowed
        if (folder != nullptr && g_path_is_absolute(folder) == FALSE) {
            g_unsetenv(name);
        }
    }
}

} // namespace vermilion
