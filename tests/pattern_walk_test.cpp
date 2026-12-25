// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for PatternWalk: what it makes of a text is what g_regex_replace() makes of it.

#include <gtest/gtest.h>

#include <glib.h>

#include <memory>
#include <random>
#include <string>
#include <vector>

#include "core/pattern_walk.h"

namespace {

using vermilion::can_match_nothing;
using vermilion::PatternWalk;
using vermilion::SearchOptions;

SearchOptions regex_of(const std::string& text) {
    SearchOptions options;
    options.text = text;
    options.regex = true;
    options.match_case = true;
    return options;
}

std::string walked(const SearchOptions& options, const std::string& text,
                   const std::string& replacement, int* count = nullptr) {
    PatternWalk walk(options, text, 0);
    std::string made;
    std::size_t done = 0;
    int matches = 0;
    while (walk.next()) {
        EXPECT_EQ(g_utf8_strlen(text.data(), static_cast<gssize>(walk.start_byte())), walk.start());
        EXPECT_EQ(g_utf8_strlen(text.data(), static_cast<gssize>(walk.end_byte())), walk.end());
        made += text.substr(done, walk.start_byte() - done) + walk.expand(replacement);
        done = walk.end_byte();
        ++matches;
    }
    if (count != nullptr) {
        *count = matches;
    }
    return made + text.substr(done);
}

std::string by_glib(const std::string& pattern, const std::string& text,
                    const std::string& replacement) {
    // Optimized, as PatternWalk and GtkSourceView have it: without that, PCRE2 10.50 leaves out the
    // second of two empty lines for `^` (seen on Arch, 25 December 2026).
    g_autoptr(GRegex) regex = g_regex_new(
        pattern.c_str(), static_cast<GRegexCompileFlags>(G_REGEX_MULTILINE | G_REGEX_OPTIMIZE),
        G_REGEX_MATCH_DEFAULT, nullptr);
    g_autofree gchar* made =
        g_regex_replace(regex, text.data(), static_cast<gssize>(text.size()), 0,
                        replacement.c_str(), G_REGEX_MATCH_DEFAULT, nullptr);
    return made != nullptr ? made : "(refused)";
}

TEST(PatternWalk, AMatchIsWhatWasThereBeforeTheFirstReplacement) {
    EXPECT_EQ(walked(regex_of("^    "), "def f():\n    if x:\n        y()\n            z()\n", ""),
              "def f():\nif x:\n    y()\n        z()\n");
    EXPECT_EQ(walked(regex_of("(?<=b)a"), "baaa", "b"), "bbaa");
    EXPECT_EQ(walked(regex_of("^> "), "> > quoted\n> once\n", ""), "> quoted\nonce\n");
}

TEST(PatternWalk, PlacesWithoutACharacterAreMatchesToo) {
    int count = 0;
    EXPECT_EQ(walked(regex_of("^"), "one\n\ntwo\n", "> ", &count), "> one\n> \n> two\n");
    EXPECT_EQ(count, 3);
    EXPECT_EQ(walked(regex_of("\\b"), "a bc", "|"), "|a| |bc|");
}

TEST(PatternWalk, GroupsAndCaseSwitchesAreFilledIn) {
    EXPECT_EQ(walked(regex_of("(\\w+)=(\\w+)"), "a=b c=d", "\\2=\\U\\1"), "b=A d=C");
}

TEST(PatternWalk, WholeWordAndMatchCaseApply) {
    SearchOptions options = regex_of("foo|ba");
    options.whole_word = true;
    options.match_case = false;
    EXPECT_EQ(walked(options, "foobar FOO ba", "x"), "foobar x x");
}

TEST(PatternWalk, ItStartsAtAByteWithTheTextBeforeInView) {
    const std::string text = "\u00e4b\u00e4b";
    PatternWalk walk(regex_of("(?<=\u00e4)b"), text, 2);
    ASSERT_TRUE(walk.next());
    EXPECT_EQ(walk.start(), 1);
    ASSERT_TRUE(walk.next());
    EXPECT_EQ(walk.start(), 3);
    EXPECT_FALSE(walk.next());
    EXPECT_FALSE(walk.next());
}

TEST(PatternWalk, APatternThatIsTooCostlyGivesUp) {
    PatternWalk walk(regex_of("^(a+)+$"), std::string(100, 'a') + "b", 0);
    while (walk.next()) {
    }
    EXPECT_TRUE(walk.gave_up());
    EXPECT_FALSE(walk.next());
}

TEST(PatternWalk, WhatGLibReplacesInRandomTexts) {
    std::mt19937 random(20261225);
    const std::vector<std::string> pieces = {"a",      "b", " ",    "\n",
                                             "\u00e4", ",", "    ", "\U0001F600"};
    const std::vector<std::string> patterns = {
        "^",        "$",       "\\b",     "a*",    "a+",        "^ +",    ", ?",     "a(?!b)",
        "(?<=b)a",  "(a)(b)?", "\\n",     "\\s+$", "(?=a)",     "^(.*)$", "[^a\\n]", "b|",
        "(\\w)\\1", "^\\s*",   "\\n\\n+", "a.b",   "\u00e4\\B", "(?i)A",  ".*?",     "x"};
    const std::vector<std::string> replacements = {"", "b", "<\\0>", "a a", "\\n"};
    for (int round = 0; round < 3000; ++round) {
        std::string text;
        for (std::size_t length = random() % 14; length > 0; --length) {
            text += pieces[random() % pieces.size()];
        }
        const std::string& pattern = patterns[random() % patterns.size()];
        const std::string& replacement = replacements[random() % replacements.size()];
        ASSERT_EQ(walked(regex_of(pattern), text, replacement), by_glib(pattern, text, replacement))
            << "text \"" << text << "\" pattern " << pattern << " with \"" << replacement << '"';
    }
}

TEST(PatternWalk, WhichPatternsCanMatchNothing) {
    for (const char* pattern : {"^", "$", "\\b", "a*", "x*", "(?=a)", "^\\s*"}) {
        EXPECT_TRUE(can_match_nothing(regex_of(pattern))) << pattern;
    }
    for (const char* pattern : {"a", "^a", "a+", "\\n", ".", "(", ""}) {
        EXPECT_FALSE(can_match_nothing(regex_of(pattern))) << pattern;
    }
    SearchOptions plain = regex_of("^");
    plain.regex = false;
    EXPECT_FALSE(can_match_nothing(plain));
}

} // namespace
