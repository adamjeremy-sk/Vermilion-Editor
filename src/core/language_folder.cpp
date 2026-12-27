// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// read_language_folder(): the names first, then each file, no further than its limit.

#include "core/language_folder.h"

#include <glib.h>

#include <algorithm>
#include <utility>

#include "core/editor_program.h"
#include "core/regular_file.h"
#include "core/result.h"
#include "core/translate.h"

namespace vermilion {

namespace {

constexpr const char* kFolderName = "languages";

Result<std::string> text_of(const std::string& path) {
    using Text = Result<std::string>;
    RegularFile file;
    const Status opened = file.open(path);
    if (!opened.is_ok()) {
        return Text::err(opened.error());
    }
    if (file.size() > kLargestLanguageFile) {
        return Text::err(Error{tr("It is too large")});
    }
    std::string text(static_cast<std::size_t>(file.size()), '\0');
    std::size_t have = 0;
    while (have < text.size()) {
        const Result<std::size_t> got = file.read(text.data() + have, text.size() - have);
        if (!got.is_ok()) {
            return Text::err(got.error());
        }
        if (got.value() == 0) {
            break;
        }
        have += got.value();
    }
    text.resize(have);
    return Text::ok(std::move(text));
}

} // namespace

std::string language_folder_path() {
    g_autofree char* built = g_build_filename(g_get_user_config_dir(), program().folder.c_str(),
                                              kFolderName, static_cast<char*>(nullptr));
    return built;
}

LanguageFolder read_language_folder(const std::string& folder) {
    LanguageFolder read;
    g_autoptr(GDir) dir = g_dir_open(folder.c_str(), 0, nullptr);
    if (dir == nullptr) {
        return read;
    }
    std::vector<std::string> names;
    while (const char* name = g_dir_read_name(dir)) {
        if (name[0] != '.' && g_str_has_suffix(name, ".lang") != FALSE) {
            names.emplace_back(name);
        }
    }
    std::sort(names.begin(), names.end());
    for (const std::string& name : names) {
        if (read.files.size() >= kMostLanguageFiles) {
            read.refused.push_back({name, tr("There are too many files")});
            break;
        }
        g_autofree char* path = g_build_filename(folder.c_str(), name.c_str(), nullptr);
        Result<std::string> text = text_of(path);
        if (text.is_ok()) {
            read.files.push_back({name, std::move(text).value()});
        } else {
            read.refused.push_back({name, text.error().message});
        }
    }
    return read;
}

} // namespace vermilion
