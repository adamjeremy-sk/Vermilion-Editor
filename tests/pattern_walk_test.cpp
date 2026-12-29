// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for PatternWalk: what it makes of a text is what g_regex_replace() makes of it.

#include <gtest/gtest.h>

#include <glib.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "core/pattern_walk.h"

namespace {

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
    // Optimized, as PatternWalk has it: without that, PCRE2 10.50 leaves out the
    // second of two empty lines for `^` (seen on Arch, 25 December 2026).
    g_autoptr(GRegex) regex = g_regex_new(
        pattern.c_str(),
        static_cast<GRegexCompileFlags>(G_REGEX_MULTILINE | G_REGEX_OPTIMIZE | G_REGEX_NEWLINE_LF),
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

TEST(PatternWalk, PlainTextIsReplacedByTheReplacementAsItIs) {
    SearchOptions options;
    options.text = "a.b";
    EXPECT_EQ(walked(options, "a.b A.B axb", "\\0\\n"), "\\0\\n \\0\\n axb");
}

// GLib's default took a page break and the like for the end of a line (GUI-5).
TEST(PatternWalk, ALineEndsWithALineFeedAlone) {
    const std::string text = "one\n\fPage two\u2028x\r\nlast\n";
    EXPECT_EQ(walked(regex_of("^"), text, "> "), "> one\n> \fPage two\u2028x\r\n> last\n");
    EXPECT_EQ(walked(regex_of("$"), text, ";"), "one;\n\fPage two\u2028x\r;\nlast;\n;");
}

// The text is searched in parts, and a walk that was stopped goes on where it was: that shows
// nowhere in what it finds.
TEST(PatternWalkTest, StoppingAndGoingOnFindsTheSame) {
    std::string text;
    for (int i = 0; i < 9000; ++i) {
        text += i % 1000 == 999 ? "caf\u00e9 needle ends\n" : "\u65e5\u672c some words here\n";
    }
    for (const char* pattern :
         {"needle", "caf.", "(?s)needle.*?needle", "ends$", "\\Bdle", "nothing",
          "(?<=\u00e9 )needle", "x*z", "\\Acaf", "(*SKIP)needle"}) {
        const SearchOptions options = regex_of(pattern);
        std::vector<int> expected;
        PatternWalk whole(options, text, 0);
        while (whole.next()) {
            expected.push_back(whole.start());
            expected.push_back(whole.end());
        }
        std::vector<int> found;
        int stops = 0;
        PatternWalk walk(options, text, 0);
        walk.ask([&stops] { return ++stops % 2 == 1; });
        while (walk.next() || walk.stopped()) {
            if (!walk.stopped()) {
                found.push_back(walk.start());
                found.push_back(walk.end());
            }
        }
        EXPECT_EQ(found, expected) << pattern;
        EXPECT_FALSE(walk.gave_up()) << pattern;
    }
}

// A group that repeats needs more memory with every character: the quick way ends at about 32 KB.
TEST(PatternWalkTest, ALongMatchOfARepeatedGroupIsFound) {
    const std::string comment = "/* " + std::string(200000, 'c') + "\n*/";
    const std::string text = "one " + comment + " two /* three */";
    const std::string quoted = "\"" + std::string(100000, 'q') + "\"";
    int count = 0;
    EXPECT_EQ(walked(regex_of("/\\*(.|\n)*?\\*/"), text, "-", &count), "one - two -");
    EXPECT_EQ(count, 2);
    EXPECT_EQ(walked(regex_of("\"([^\"\\\\]|\\\\.)*\""), quoted + "x", "-", &count), "-x");
}

// Each start reads the text to its end, and more than the quick way has memory for: none is long,
// but all of them take minutes. Behind much that is quick it is noticed as well.
TEST(PatternWalkTest, ManyCostlyStartsAreStoppedSoon) {
    std::string text;
    for (int i = 0; i < 300000; ++i) {
        text += "some ordinary words\n";
    }
    for (int i = 0; i < 9000; ++i) {
        text += "START of a job that has no other end here\n";
    }
    PatternWalk walk(regex_of("(?s)START(?:(?!END).)*STOP|words\\b(?<=x)"), text, 0);
    const std::int64_t begin = g_get_monotonic_time();
    std::int64_t last = begin;
    std::int64_t longest = 0;
    walk.ask([&] {
        const std::int64_t now = g_get_monotonic_time();
        longest = std::max(longest, now - last);
        last = now;
        return now - begin > 1500000;
    });
    EXPECT_FALSE(walk.next());
    EXPECT_TRUE(walk.stopped());
    EXPECT_FALSE(walk.gave_up());
    EXPECT_LT(longest, 1000000); // about 100000 with nothing else to do
}

// Each call of the library runs to the end of the text here: many small parts would take minutes.
// The parts go by the clock, so a busy computer needs more of them (about 15 alone, 60 with every
// core at work), but parts that only shrink are soon thousands.
TEST(PatternWalkTest, CallsWithCostsOfTheirOwnAreFew) {
    std::string text;
    while (text.size() < 40000000) {
        text += "some ordinary words in a line of sixty characters or about so\n";
    }
    PatternWalk walk(regex_of("\\w+[^!]*!"), text, 0);
    int asked = 0;
    walk.ask([&asked] { return ++asked == 500; });
    EXPECT_FALSE(walk.next());
    EXPECT_FALSE(walk.gave_up());
    EXPECT_FALSE(walk.stopped());
}

} // namespace
