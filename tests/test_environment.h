// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The environment of a display test, set before GTK starts: from then on other threads read it.

#pragma once

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <filesystem>
#include <string>
#include <system_error>

namespace test_environment {

// Sets a variable of the environment for the rest of the process. GTK starts threads (Pango loads
// the fonts on one) that call getenv(), and a setenv() at that moment moves the list they are
// reading: a crash now and then, on a busy machine. So a call after GTK's start fails the test.
inline void set_before_gtk(const char* name, const std::string& value) {
    EXPECT_FALSE(gtk_is_initialized()) << name << " is set after GTK has started";
    g_setenv(name, value.c_str(), TRUE);
}

// Has GTK show its own dialogs for files and printing. Where a desktop portal runs, as on most
// desktops, GTK leaves them to it (files always, printing since 4.18): that dialog belongs to
// another program, so no test can see it or press its buttons. Called before GTK starts.
inline void use_gtk_dialogs() {
    set_before_gtk("GDK_DEBUG", "no-portals");
}

// The process's own cache folder, which XDG_CACHE_HOME names: GTK and the GL driver write there,
// never into the person's ~/.cache. Called before GTK starts; the suite that called it removes it
// at its end, and a later suite of the same process gets it again, empty.
inline const std::string& cache_folder() {
    static const std::string folder = [] {
        g_autofree char* made = g_dir_make_tmp("vermilion-test-cache-XXXXXX", nullptr);
        EXPECT_NE(made, nullptr);
        const std::string path = made != nullptr ? made : "";
        if (!path.empty()) {
            set_before_gtk("XDG_CACHE_HOME", path);
        }
        return path;
    }();
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    return folder;
}

inline void remove_cache_folder() {
    std::error_code ec;
    std::filesystem::remove_all(cache_folder(), ec);
}

} // namespace test_environment
