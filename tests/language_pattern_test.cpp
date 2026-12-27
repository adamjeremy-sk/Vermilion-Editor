// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of one pattern of a language: matching, groups, the parts that come from a start, limits.

#include <glib.h>
#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <utility>

#include "core/language_pattern.h"

namespace {

using namespace vermilion;

std::shared_ptr<const LanguagePattern> made(const std::string& text, bool anchored = false) {
    auto pattern = LanguagePattern::make(text, anchored);
    EXPECT_TRUE(pattern.is_ok()) << text;
    return pattern.is_ok() ? pattern.value() : nullptr;
}

TEST(LanguagePatternTest, WhereItMatches) {
    const auto pattern = made("b(c)?(?<name>d+)");
    ASSERT_TRUE(pattern->match("a bdd bcd", 0));
    EXPECT_EQ(pattern->start(), 2u);
    EXPECT_EQ(pattern->end(), 5u);
    EXPECT_EQ(pattern->start(1), LanguagePattern::kNone);
    EXPECT_EQ(pattern->group("name"), 2);
    EXPECT_EQ(pattern->group("other"), -1);
    EXPECT_EQ(pattern->matched(pattern->start(2), pattern->end(2)), "dd");
    ASSERT_TRUE(pattern->match("a bdd bcd", 3));
    EXPECT_EQ(pattern->start(), 6u);
    EXPECT_FALSE(pattern->match("a bdd", 4));
}

TEST(LanguagePatternTest, AnAnchoredOneOnlyWhereTheLookBegins) {
    const auto pattern = made("\\bb", true);
    EXPECT_FALSE(pattern->match("a b", 0));
    EXPECT_TRUE(pattern->match("a b", 2));
    EXPECT_FALSE(pattern->match("ab", 1)); // it sees what stands before
}

TEST(LanguagePatternTest, LettersOfEveryScript) {
    EXPECT_TRUE(made("^\\w+$")->match("Größe", 0));
    EXPECT_TRUE(made("(?i)ÄRGER")->match("ärger", 0));
}

TEST(LanguagePatternTest, OneThatIsWrongIsRefused) {
    EXPECT_FALSE(LanguagePattern::make("(a", false).is_ok());
    EXPECT_FALSE(LanguagePattern::make("[", false).is_ok());
}

TEST(LanguagePatternTest, OneThatNeverEndsIsNoMatch) {
    const auto pattern = made("(a+)+$");
    const auto began = std::chrono::steady_clock::now();
    EXPECT_FALSE(pattern->match(std::string(5000, 'a') + "b", 0));
    EXPECT_LT(std::chrono::steady_clock::now() - began, std::chrono::seconds(10));
}

TEST(LanguagePatternTest, WhatTheStartMatched) {
    EXPECT_TRUE(needs_start("^\\%{1@start}$"));
    EXPECT_FALSE(needs_start("^\\%{c:escape}$"));
    const std::string end = with_start("^\\%{tag@start}$", [](const std::string& name) {
        return name == "tag" ? std::string("E.F") : std::string();
    });
    EXPECT_TRUE(made(end)->match("E.F", 0));
    EXPECT_FALSE(made(end)->match("EOF", 0)); // it is taken as it stands
    PatternPart part;
    ASSERT_TRUE(next_part("ab\\%{c}d", 0, &part));
    EXPECT_EQ(part.begin, 2u);
    EXPECT_EQ(part.end, 7u);
    EXPECT_EQ(part.inside, "c");
    EXPECT_FALSE(next_part("ab\\%{c}d", 7, &part));
}

// The limits of PCRE2 count steps, and one step may read a whole line.
TEST(LanguagePatternTest, ALongLineTakesItsTimeAndNoMore) {
    using Clock = std::chrono::steady_clock;
    const std::string digits = std::string(340000, '0') + "ge"; // without an "e" it is no work
    const std::string letters = std::string(340000, 'a') + "c";
    const auto strange =
        LanguagePattern::make("(?:(?=[^\\x{1}]*+)a|b)*c(?!)", false, false).value();
    const auto forth = made("[0-9]+[.]?[0-9]*[eE]");
    const auto forth_here = made("[0-9]+[.]?[0-9]*[eE]", true);
    for (const auto& [pattern, line] :
         {std::pair{strange, &letters}, {forth, &digits}, {forth_here, &digits}}) {
        const auto begin = Clock::now();
        EXPECT_FALSE(pattern->match(*line, 0, g_get_monotonic_time() + 50000));
        EXPECT_TRUE(pattern->gave_up());
        EXPECT_LT(Clock::now() - begin, std::chrono::milliseconds(1000)); // 13 s without
    }
    const std::string number = std::string(20000, '0') + "e";
    ASSERT_TRUE(forth_here->match(number, 0, g_get_monotonic_time() + 5000000));
    EXPECT_EQ(forth_here->end(), number.size()) << "the same match as in a short line";
}

// Making it cannot be stopped: 5 ms for each of these ranges.
TEST(LanguagePatternTest, OneThatTakesTooLongToMakeIsRefused) {
    for (const std::string range : {"\u0100-\U0010FFFD", "\\o{400}-\\o{4177775}"}) {
        std::string many = "(?i)[";
        for (int i = 0; i < 100; ++i) {
            many += range;
        }
        EXPECT_FALSE(LanguagePattern::make(many + "]", false, false).is_ok()) << range;
        EXPECT_TRUE(LanguagePattern::make("(?i)[" + range + "]", false, false).is_ok()) << range;
    }
    std::string many = "(?i)[";
    for (int i = 0; i < 100; ++i) {
        many += "\\u0100-\\uFFFE";
    }
    EXPECT_FALSE(LanguagePattern::make(many + "]", false, false).is_ok());
    EXPECT_TRUE(LanguagePattern::make("(?i)[a-z0-9_\\-]+-->", false, false).is_ok());
}

} // namespace
