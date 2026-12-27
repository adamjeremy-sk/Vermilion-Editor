// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the list of languages: every file of the program can be read; the guess from a name.

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <string>

#include "core/language_list.h"
#include "language_test_util.h"

namespace {

using namespace vermilion;

std::string id_of(const LanguageInfo* language) {
    return language != nullptr ? language->id : "";
}

TEST(LanguageListTest, EveryLanguageOfTheProgramCanBeRead) {
    LanguageList& list = test::all_languages();
    EXPECT_EQ(test::language_texts().size(), 176u);
    const std::string text = "word \"text\" 'c' /* a */ // b\n";
    for (const std::string& file : test::language_texts()) {
        const std::size_t at = file.find("<language");
        const std::size_t id = file.find(" id=\"", at) + 5;
        std::string name = file.substr(id, file.find('"', id) - id);
        std::transform(name.begin(), name.end(), name.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const LanguageInfo* info = list.find(name);
        ASSERT_NE(info, nullptr) << name;
        const auto highlighter = list.highlighter(info->id);
        if (file.find("hidden=\"true\"") != std::string::npos) {
            continue; // parts for the files of others: some have no text of their own
        }
        ASSERT_NE(highlighter, nullptr) << name << ": " << list.read_error();
        LineLooks looks;
        highlighter->read(text, kFirstLine, true, &looks);
        EXPECT_FALSE(looks.gave_up) << name;
    }
}

TEST(LanguageListTest, TheLanguageOfAFileName) {
    LanguageList& list = test::all_languages();
    EXPECT_EQ(id_of(list.guess("main.c", "text/x-csrc")), "c");
    EXPECT_EQ(id_of(list.guess("main.cpp", "")), "cpp");
    EXPECT_EQ(id_of(list.guess("Makefile", "text/x-makefile")), "makefile");
    EXPECT_EQ(id_of(list.guess("CMakeLists.txt", "text/plain")), "cmake");
    EXPECT_EQ(id_of(list.guess("a.py", "text/x-python3")), "python3");
    EXPECT_EQ(id_of(list.guess("notes.txt", "text/plain")), "");
    EXPECT_EQ(id_of(list.guess("", "")), "");
    EXPECT_EQ(id_of(list.guess("", "text/html")), "html");
}

TEST(LanguageListTest, WhatAFileSaysOfItsLanguage) {
    const LanguageInfo* python = test::all_languages().find("python3");
    ASSERT_NE(python, nullptr);
    EXPECT_EQ(python->name, "Python");
    EXPECT_EQ(python->section, "Script");
    EXPECT_EQ(test::all_languages().find("nothing"), nullptr);
}

TEST(LanguageListTest, OneThatIsWrongIsNotTakenIn) {
    LanguageList list;
    EXPECT_FALSE(list.add("").is_ok());
    EXPECT_FALSE(list.add("<style-scheme id=\"a\"/>").is_ok());
    const std::string file = "<language id=\"a\" name=\"A\" version=\"2.0\"><definitions>"
                             "<context id=\"a\"><match>(</match></context></definitions>"
                             "</language>";
    EXPECT_TRUE(list.add(file).is_ok());
    EXPECT_FALSE(list.add(file).is_ok()); // it is there already
    EXPECT_EQ(list.highlighter("a"), nullptr);
    EXPECT_FALSE(list.read_error().empty());
    EXPECT_EQ(list.highlighter("b"), nullptr);
}

} // namespace
