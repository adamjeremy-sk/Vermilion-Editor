// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Finds the translations beside the program and starts them.

#include "ui/start_language.h"

#include <gtk/gtk.h>

#include <cstdio>
#include <string>
#include <string_view>

#include "core/editor_settings.h"
#include "core/settings_file.h"
#include "core/translate.h"
#include "ui/gtkx/string.h"

namespace vermilion::ui {

namespace {

// Whether a language's folder in `folder` holds a catalogue of the program. Other programs have
// theirs there too, so that the folder alone says nothing.
bool has_translations(const char* folder) {
    GDir* languages = g_dir_open(folder, 0, nullptr);
    if (languages == nullptr) {
        return false;
    }
    const std::string name = std::string(translation_domain()) + ".mo";
    bool found = false;
    while (const char* language = found ? nullptr : g_dir_read_name(languages)) {
        g_autofree char* file =
            g_build_filename(folder, language, "LC_MESSAGES", name.c_str(), nullptr);
        found = g_file_test(file, G_FILE_TEST_IS_REGULAR) != FALSE;
    }
    g_dir_close(languages);
    return found;
}

// In the locale C every letter beyond ASCII came out as "?" (SYSTEM-2), although the texts were in
// the language of the settings: GLib changes what it prints into the locale's own characters. A
// terminal of today reads UTF-8 whatever the locale says. Another charset (Latin-1) is real, and
// GLib goes on writing it.
void print_letters_as_they_are() {
    const char* charset = nullptr; // borrowed
    if (g_get_charset(&charset) != FALSE || std::string_view(charset) != "ANSI_X3.4-1968") {
        return;
    }
    g_set_print_handler([](const char* text) {
        std::fputs(text, stdout);
        std::fflush(stdout);
    });
    g_set_printerr_handler([](const char* text) {
        std::fputs(text, stderr);
        std::fflush(stderr);
    });
}

} // namespace

std::string translations_folder(const std::string& program) {
    g_autofree char* bin = g_path_get_dirname(program.c_str());
    g_autofree char* prefix = g_path_get_dirname(bin);
    g_autofree char* beside = g_build_filename(prefix, "share", "locale", nullptr);
    // install.sh puts them there, where XDG_DATA_HOME says, and the program into ~/.local/bin.
    g_autofree char* own = g_build_filename(g_get_user_data_dir(), "locale", nullptr);
    for (const char* folder : {beside, own}) {
        if (has_translations(folder)) {
            return folder;
        }
    }
    return VERMILION_LOCALE_DIR;
}

void start_language() {
    SettingsFile file(SettingsFile::default_path());
    file.load();
    const std::string program = gtkx::take_string(g_file_read_link("/proc/self/exe", nullptr));
    start_translations(translations_folder(program), load_settings(file).language);
    gtk_disable_setlocale(); // it is done, and GTK's own would undo a part of it
    print_letters_as_they_are();
}

} // namespace vermilion::ui
