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

} // namespace
