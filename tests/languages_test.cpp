// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the program's languages and of the one guessed from a file's name (no display needed):
// extensions and whole names with and without a path, a name that only its content type finds, and
// the names of plain text.

#include "ui/languages.h"

#include <gtest/gtest.h>

#include <string>

namespace {

using vermilion::LanguageInfo;
using vermilion::ui::language_of_file;
using vermilion::ui::languages;

// The id of the language guessed for `file` ("cpp"); empty for none.
std::string id_of(const std::string& file) {
    const LanguageInfo* language = language_of_file(file);
    return language != nullptr ? language->id : "";
}

TEST(LanguagesTest, AnExtensionGivesItsLanguageWithOrWithoutAPath) {
    EXPECT_EQ(id_of("main.cpp"), "cpp");
    EXPECT_EQ(id_of("/home/adam/Projects/vermilion/src/ui/main.cpp"), "cpp");
    EXPECT_EQ(id_of("../include/a.h"), "chdr");
    EXPECT_EQ(id_of("/tmp/README.md"), "markdown");
}

TEST(LanguagesTest, AWholeNameCountsWithOrWithoutAPath) {
    EXPECT_EQ(id_of("CMakeLists.txt"), "cmake");
    EXPECT_EQ(id_of("/home/adam/Projects/vermilion/CMakeLists.txt"), "cmake");
    EXPECT_EQ(id_of("/srv/app/Dockerfile"), "docker");
    EXPECT_EQ(id_of("/home/adam/.bashrc"), "sh");
    EXPECT_EQ(id_of("/home/adam/Projects/tool/meson.build"), "meson");
}

TEST(LanguagesTest, ANameThatOnlyItsContentTypeFindsCounts) {
    EXPECT_EQ(id_of("Makefile"), "makefile");
    EXPECT_EQ(id_of("/home/adam/Projects/tool/Makefile"), "makefile");
}

TEST(LanguagesTest, OtherNamesArePlainText) {
    EXPECT_EQ(id_of("notes.txt"), "");
    EXPECT_EQ(id_of("/tmp/x.unknownext"), "");
    EXPECT_EQ(id_of("/home/adam/script"), "");
    EXPECT_EQ(id_of("/a/folder/"), "");
    EXPECT_EQ(id_of(""), "");
}

TEST(LanguagesTest, TheLanguagesAreInTheProgram) {
    for (const char* id : {"c", "python3", "html", "sh", "yaml", "r"}) {
        ASSERT_NE(languages().find(id), nullptr) << id;
        EXPECT_NE(languages().highlighter(id), nullptr) << languages().read_error();
    }
}

} // namespace
