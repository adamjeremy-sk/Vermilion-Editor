// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for file names as a window shows them.

#include <gtest/gtest.h>

#include <string>

#include "core/shown_name.h"

namespace {

using vermilion::breakable_text;
using vermilion::shown_basename;
using vermilion::shown_path;

const std::string kBreak = "\u200B";

TEST(ShownName, AnOrdinaryNameIsShownAsItIs) {
    EXPECT_EQ(shown_basename("/home/a/caf\u00e9 \u6f22.txt"), "caf\u00e9 \u6f22.txt");
    EXPECT_EQ(shown_path("/home/a/b.txt"), "/home/a/b.txt");
}

TEST(ShownName, AControlCharacterIsShownAsItsSign) {
    EXPECT_EQ(shown_basename("/x/a\n\nb\x1B.txt"), "a\u240A\u240Ab\u241B.txt");
    EXPECT_EQ(shown_path("/x\ty/a\x7F"), "/x\u2409y/a\u2421");
    EXPECT_EQ(shown_basename("/x/a\u0085b\u2029c"), "a\uFFFDb\uFFFDc");
}

TEST(ShownName, AByteThatIsNoUtf8IsReplaced) {
    EXPECT_EQ(shown_basename("/x/caf\xE9.txt"), "caf\uFFFD.txt");
}

// SECURITY-3: "report<U+202E>txt.sh" read as "reporths.txt", and so did the sentence after it.
TEST(ShownName, AMarkOfTheDirectionOfWritingIsReplaced) {
    for (const char* mark :
         {"\u061C", "\u200E", "\u200F", "\u202A", "\u202E", "\u2066", "\u2069"}) {
        const std::string name = std::string("a") + mark + "b";
        EXPECT_EQ(shown_basename("/x/" + name), "a\uFFFDb");
        EXPECT_EQ(shown_path("/" + name), "/a\uFFFDb");
        EXPECT_EQ(vermilion::shown_name(name), "a\uFFFDb");
        EXPECT_EQ(breakable_text(name + "\n\tc"), "a\uFFFDb\n\tc");
    }
    EXPECT_EQ(shown_basename("/x/\u05D0\u200Db"),
              "\u05D0\u200Db"); // a joiner is a part of its word
}

TEST(ShownName, OfAVeryLongNameTheMiddleIsLeftOut) {
    const std::string most(vermilion::kLongestShown, 'x');
    EXPECT_EQ(shown_basename("/a/" + most), most);
    const std::string name = "start" + std::string(100000, '\n') + "\u00e9nd.txt";
    const std::string shown = vermilion::shown_name(name);
    EXPECT_EQ(shown.substr(0, 8), "start\u240A");
    EXPECT_NE(shown.find("\u2026"), std::string::npos);
    EXPECT_EQ(shown.substr(shown.size() - 8), "\u00e9nd.txt");
    EXPECT_EQ(vermilion::shortened(std::string(1000, 'a') + std::string(1000, 'b')),
              std::string(99, 'a') + "\u2026" + std::string(100, 'b'));
    EXPECT_EQ(vermilion::shown_whole_path("/" + std::string(300, 'y')),
              "/" + std::string(300, 'y'));
}

// SECURITY-4 of 0.9.1: a name that comes in the system's own reason has no other door.
TEST(ShortWords, AGiantWordLosesItsMiddle) {
    const std::string giant(100000, 'a');
    const std::string made =
        vermilion::short_words("Could not open /" + giant + ".txt: too long\n");
    EXPECT_LT(made.size(), 300U);
    EXPECT_EQ(made.substr(0, 17), "Could not open /a");
    EXPECT_EQ(made.substr(made.size() - 16), "a.txt: too long\n");
    EXPECT_LT(breakable_text(giant).size(), 300U);
    const std::string path = "/" + std::string(390, 'b');
    EXPECT_EQ(vermilion::short_words("in " + path + "  twice\n\nx"), "in " + path + "  twice\n\nx");
    EXPECT_EQ(vermilion::short_words(""), "");
}

TEST(BreakableText, OnlyALongWordGetsPlacesForALineBreak) {
    EXPECT_EQ(breakable_text("a b\nc"), "a b\nc");
    EXPECT_EQ(breakable_text(std::string(40, 'x') + " " + std::string(40, 'y')),
              std::string(40, 'x') + " " + std::string(40, 'y'));
    EXPECT_EQ(breakable_text(std::string(100, 'x')),
              std::string(40, 'x') + kBreak + std::string(40, 'x') + kBreak + std::string(20, 'x'));
}

TEST(BreakableText, AMarkStaysWithItsLetter) {
    const std::string text = std::string(40, 'x') + "\u0301" + "y";
    EXPECT_EQ(breakable_text(text), std::string(40, 'x') + "\u0301" + kBreak + "y");
}

// Names that look the same are told apart. What scripts and emoji need stays.
TEST(ShownName, WhatShowsNothingIsReplaced) {
    for (const char* nothing :
         {"\u200B", "\u2060", "\uFEFF", "\u00AD", "\u3164", "\u115F", "\U000E0041", "\u2063",
          "\uFFA0", "\u034F", "\u180E", "\u200D", "\u200C", "\uFE0F", "\uFE00", "\U000E0100"}) {
        EXPECT_EQ(shown_basename(std::string("/x/a") + nothing + ".txt"), "a\uFFFD.txt");
        EXPECT_EQ(shown_basename(std::string("/x/") + nothing + "a"), "\uFFFDa");
        EXPECT_EQ(breakable_text(std::string("a") + nothing + " b"), "a\uFFFD b");
    }
    for (const char* needed :
         {"\u0645\u06CC\u200C\u062E\u0648\u0627\u0647\u0645", "\u0915\u094D\u200D\u0937",
          "\U0001F468\u200D\U0001F469\u200D\U0001F467", "\u2764\uFE0F", "1\uFE0F\u20E3",
          "\u8FBB\U000E0100", "\u00A0x", "e\u0301"}) {
        EXPECT_EQ(shown_basename(std::string("/x/") + needed), needed);
    }
}

} // namespace
