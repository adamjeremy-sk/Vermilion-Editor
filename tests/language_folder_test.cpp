// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the folder for language files of one's own: what in it is read, and what is refused.

#include "core/language_folder.h"

#include <gtest/gtest.h>
#include <sys/stat.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "settings_test_dir.h"

namespace {

using vermilion::LanguageFolder;
using vermilion::read_language_folder;

class LanguageFolderTest : public settings_test::SettingsDir {
protected:
    void put_file(const std::string& name, const std::string& text) const {
        std::filesystem::create_directories(folder_);
        std::ofstream(folder_ + "/" + name, std::ios::binary) << text;
    }
};

TEST_F(LanguageFolderTest, WithoutTheFolderThereIsNothing) {
    const LanguageFolder read = read_language_folder(folder_);
    EXPECT_TRUE(read.files.empty());
    EXPECT_TRUE(read.refused.empty());
    EXPECT_FALSE(folder_exists()); // and it is not made
}

TEST_F(LanguageFolderTest, OnlyLanguageFilesAreRead) {
    put_file("b.lang", "two");
    put_file("a.lang", "one");
    put_file("notes.txt", "no");
    put_file(".hidden.lang", "no");
    const LanguageFolder read = read_language_folder(folder_);
    ASSERT_EQ(read.files.size(), 2u);
    EXPECT_EQ(read.files[0].name, "a.lang");
    EXPECT_EQ(read.files[0].text, "one");
    EXPECT_EQ(read.files[1].text, "two");
    EXPECT_TRUE(read.refused.empty());
}

TEST_F(LanguageFolderTest, WhatIsNoFileOrTooLargeIsRefused) {
    put_file("large.lang", std::string(vermilion::kLargestLanguageFile + 1, 'x'));
    put_file("most.lang", std::string(vermilion::kLargestLanguageFile, 'x'));
    ASSERT_EQ(mkfifo((folder_ + "/pipe.lang").c_str(), 0600), 0);
    std::filesystem::create_directory(folder_ + "/folder.lang");
    std::filesystem::create_symlink("/dev/zero", folder_ + "/zero.lang");
    std::filesystem::create_symlink("nowhere", folder_ + "/gone.lang");
    const LanguageFolder read = read_language_folder(folder_);
    ASSERT_EQ(read.files.size(), 1u);
    EXPECT_EQ(read.files[0].name, "most.lang");
    ASSERT_EQ(read.refused.size(), 5u);
    EXPECT_EQ(read.refused[0].file, "folder.lang");
    EXPECT_EQ(read.refused[2].file, "large.lang");
    EXPECT_EQ(read.refused[2].reason, "It is too large");
}

TEST_F(LanguageFolderTest, ThereIsALimitToTheNumberOfFiles) {
    for (std::size_t i = 0; i < vermilion::kMostLanguageFiles + 20; ++i) {
        put_file(std::to_string(1000 + i) + ".lang", "x");
    }
    const LanguageFolder read = read_language_folder(folder_);
    EXPECT_EQ(read.files.size(), vermilion::kMostLanguageFiles);
    ASSERT_EQ(read.refused.size(), 1u);
    EXPECT_EQ(read.refused[0].reason, "There are too many files");
}

} // namespace
