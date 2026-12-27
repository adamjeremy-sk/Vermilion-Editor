// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The program's own language files, for the tests that read them.

#pragma once

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/language_list.h"

namespace vermilion::test {

inline std::string read_whole(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// The texts of res/languages, once for the program: a LanguageList points into them.
inline const std::vector<std::string>& language_texts() {
    static const std::vector<std::string> texts = [] {
        std::vector<std::filesystem::path> paths;
        for (const auto& entry : std::filesystem::directory_iterator(VERMILION_LANGUAGE_DIR)) {
            paths.push_back(entry.path());
        }
        std::sort(paths.begin(), paths.end());
        std::vector<std::string> read;
        read.reserve(paths.size());
        for (const auto& path : paths) {
            read.push_back(read_whole(path));
        }
        return read;
    }();
    return texts;
}

inline LanguageList& all_languages() {
    static LanguageList list;
    static const bool filled = [] {
        for (const std::string& text : language_texts()) {
            const Status added = list.add(text);
            EXPECT_TRUE(added.is_ok()) << (added.is_ok() ? "" : added.error().message);
        }
        return true;
    }();
    (void)filled;
    return list;
}

} // namespace vermilion::test
