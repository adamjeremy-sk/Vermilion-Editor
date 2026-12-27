// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of one pattern of a language: matching, groups, the parts that come from a start, limits.

#include <gtest/gtest.h>

#include <chrono>
#include <string>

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

} // namespace
