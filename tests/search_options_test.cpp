// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the search options and the check of a regular expression pattern.

#include <gtest/gtest.h>

#include <optional>
#include <string>

#include "core/search_options.h"

namespace {

using vermilion::pattern_error;
using vermilion::search_enabled;
using vermilion::search_pattern;
using vermilion::SearchOptions;

SearchOptions regex_of(const std::string& text, bool match_case = false) {
    SearchOptions options;
    options.text = text;
    options.regex = true;
    options.match_case = match_case;
    return options;
}

TEST(SearchOptions, TheDefaultsAreAnEmptyCaseBlindPlainSearch) {
    SearchOptions options;
    EXPECT_EQ(options.text, std::string());
    EXPECT_FALSE(options.match_case);
    EXPECT_FALSE(options.whole_word);
    EXPECT_FALSE(options.regex);
    EXPECT_FALSE(search_enabled(options));
}

TEST(SearchOptions, ASearchIsEnabledWhenTheTextIsNotEmpty) {
    SearchOptions options;
    options.text = " ";
    EXPECT_TRUE(search_enabled(options));
}

TEST(SearchOptions, TwoOptionSetsAreEqualWhenEveryFieldIs) {
    SearchOptions a;
    a.text = "abc";
    SearchOptions b = a;
    EXPECT_TRUE(a == b);
    EXPECT_FALSE(a != b);
    b.match_case = true;
    EXPECT_FALSE(a == b);
    EXPECT_TRUE(a != b);
    b = a;
    b.whole_word = true;
    EXPECT_TRUE(a != b);
    b = a;
    b.regex = true;
    EXPECT_TRUE(a != b);
    b = a;
    b.text = "abd";
    EXPECT_TRUE(a != b);
}

TEST(SearchPattern, ARegularExpressionIsTheTextAsTyped) {
    EXPECT_EQ(search_pattern(regex_of("foo|bar")), "foo|bar");
    SearchOptions options = regex_of("(b)(a)r|x");
    options.whole_word = true;
    EXPECT_EQ(search_pattern(options), "\\b(?:(b)(a)r|x)\\b");
}

TEST(SearchPattern, PlainTextIsEscaped) {
    SearchOptions options;
    options.text = "a.b|1";
    EXPECT_EQ(search_pattern(options), "(?:a\\.b\\|1)");
    options.whole_word = true;
    EXPECT_EQ(search_pattern(options), "(?<!\\w)(?:a\\.b\\|1)(?!\\w)");
}

TEST(PatternError, APlainSearchHasNoPatternToCheck) {
    SearchOptions options;
    options.text = "(";
    EXPECT_FALSE(pattern_error(options).has_value());
    options.text = "[a-";
    EXPECT_FALSE(pattern_error(options).has_value());
}

TEST(PatternError, AnEmptyRegularExpressionIsNotAnError) {
    EXPECT_FALSE(pattern_error(regex_of("")).has_value());
}

TEST(PatternError, AValidPatternHasNoError) {
    EXPECT_FALSE(pattern_error(regex_of("a(b)c")).has_value());
    EXPECT_FALSE(pattern_error(regex_of("^\\s*#include\\b")).has_value());
    EXPECT_FALSE(pattern_error(regex_of("(?<!a)b")).has_value());
    EXPECT_FALSE(pattern_error(regex_of("(?<name>x+)\\k<name>")).has_value());
    EXPECT_FALSE(pattern_error(regex_of("line one\\nline two")).has_value());
}

TEST(PatternError, ABrokenPatternGivesAReason) {
    for (const char* text : {"(", "a)", "[a-", "*", "a{2,1}", "(?<n>a)(?<n>b)", "\\"}) {
        std::optional<std::string> error = pattern_error(regex_of(text));
        EXPECT_TRUE(error.has_value()) << text;
        if (error.has_value()) {
            EXPECT_FALSE(error->empty()) << text;
        }
    }
}

TEST(PatternError, MatchCaseDoesNotChangeWhetherAPatternIsValid) {
    EXPECT_FALSE(pattern_error(regex_of("abc", true)).has_value());
    EXPECT_FALSE(pattern_error(regex_of("abc", false)).has_value());
    EXPECT_TRUE(pattern_error(regex_of("(", true)).has_value());
    EXPECT_TRUE(pattern_error(regex_of("(", false)).has_value());
}

TEST(PatternError, WholeWordDoesNotChangeTheCheck) {
    SearchOptions good = regex_of("a+");
    good.whole_word = true;
    EXPECT_FALSE(pattern_error(good).has_value());
    SearchOptions bad = regex_of("(");
    bad.whole_word = true;
    EXPECT_TRUE(pattern_error(bad).has_value());
}

TEST(PatternError, WholeWordChecksThePatternInsideItsGroupToo) {
    SearchOptions comment = regex_of("(?x) a #note");
    EXPECT_FALSE(pattern_error(comment).has_value());
    comment.whole_word = true;
    EXPECT_TRUE(pattern_error(comment).has_value());
    SearchOptions unbalanced = regex_of("a)|(b");
    EXPECT_TRUE(pattern_error(unbalanced).has_value());
    unbalanced.whole_word = true;
    EXPECT_TRUE(pattern_error(unbalanced).has_value());
}

// Plain text is searched as a pattern, which has a longest length.
TEST(PatternError, OnlyVeryLongPlainTextHasOne) {
    SearchOptions options;
    options.text = std::string(20000, 'a');
    EXPECT_FALSE(pattern_error(options).has_value());
    options.text = std::string(200000, 'a');
    EXPECT_EQ(pattern_error(options), "The text is too long to search for.");
}

// One byte is no character, and no place in a text.
TEST(PatternError, APatternForSingleBytesIsRefused) {
    for (const char* pattern : {"\\C", "a\\C+", "\\Qx\\E\\C", "\\\\\\C"}) {
        EXPECT_TRUE(pattern_error(regex_of(pattern)).has_value()) << pattern;
    }
    for (const char* pattern : {"\\\\C", "\\Q\\C\\E", "C", "[C]"}) {
        EXPECT_FALSE(pattern_error(regex_of(pattern)).has_value()) << pattern;
    }
}

} // namespace
