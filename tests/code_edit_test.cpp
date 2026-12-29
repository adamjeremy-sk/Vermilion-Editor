// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the editing commands of a code view: indenting, new lines, moving lines and words, and
// counting numbers up and down.

#include "flow/code_edit.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <random>
#include <string>
#include <vector>

#include "marked_text.h"
#include "ui/pango_words.h"

namespace {

using namespace vermilion;
using vermilion::test::after;

constexpr IndentUnit kSpaces{4, true};
constexpr IndentUnit kTabs{4, false};

std::string in(const std::string& marked, const IndentUnit& unit = kSpaces) {
    return after(marked, [&](EditedText& text) { indent_lines(text, unit); });
}
std::string out(const std::string& marked, const IndentUnit& unit = kSpaces) {
    return after(marked, [&](EditedText& text) { unindent_lines(text, unit); });
}
std::string tab(const std::string& marked, const IndentUnit& unit = kSpaces) {
    return after(marked, [&](EditedText& text) { insert_indent(text, unit); });
}
std::string move(const std::string& marked, bool down) {
    return after(marked, [&](EditedText& text) { move_lines(text, down); });
}
std::string word(const std::string& marked, int step) {
    return after(marked, [&](EditedText& text) {
        TextWords words(text, vermilion::ui::pango_word_breaks);
        move_word(words, step > 0);
    });
}
std::string number(const std::string& marked, int step) {
    return after(marked, [&](EditedText& text) {
        TextWords words(text, vermilion::ui::pango_word_breaks);
        change_number(words, step);
    });
}

TEST(CodeEditTest, SeveralLinesGoInAndOutAndStaySelected) {
    EXPECT_EQ(in("^one\n\ntwo|\nthree"), "^    one\n\n    two|\nthree");
    EXPECT_EQ(in("|one\ntwo^", kTabs), "|\tone\n\ttwo^");
    EXPECT_EQ(out("^    one\n  two\n\tthree|"), "^one\ntwo\nthree|");
    EXPECT_EQ(out("^one\ntwo|"), "^one\ntwo|");
}

// Tab again and again: the text itself is never replaced.
TEST(CodeEditTest, AWholeLineStaysAWholeLine) {
    EXPECT_EQ(in("^one|"), "^    one|");
    EXPECT_EQ(in(in("|one^")), "|        one^");
    EXPECT_EQ(out(in("^  one|\ntwo")), "^  one|\ntwo");
    EXPECT_EQ(in("one|"), "    one|"); // the cursor alone
    EXPECT_EQ(in("|one"), "    |one");
}

// Very many lines are changed in blocks, and come out as one by one.
TEST(CodeEditTest, ManyLinesComeOutAsFewDo) {
    const std::vector<std::string> kinds = {"",        "a",   "  b",  "\tc",  " \t d",
                                            "      e", "   ", "\t\t", "äö ü", "\t  \t日本"};
    std::mt19937 random(3);
    for (const bool goes_in : {true, false}) {
        std::string text = "x\n  fir^st\n";
        std::string first = goes_in ? in("  fir^st|", kTabs) : out("  fir^st|", kTabs);
        first.erase(first.find('|'), 1);
        std::string want = "x\n" + first + "\n";
        for (int i = 0; i < 45000; ++i) {
            const std::string& line = kinds[random() % kinds.size()];
            text += line + "\n";
            const std::string one = goes_in ? in("|" + line, kTabs) : out("|" + line, kTabs);
            std::string plain = one;
            plain.erase(plain.find('|'), 1);
            want += plain + "\n";
        }
        text += "\tla|st\nbehind\n";
        const std::string got = goes_in ? in(text, kTabs) : out(text, kTabs);
        const std::string last = goes_in ? in("\tla|st", kTabs) : out("\tla|st", kTabs);
        want += last + "\nbehind\n";
        EXPECT_TRUE(got == want) << goes_in;
    }
}

// A selection that ends at the start of a line leaves that line alone.
TEST(CodeEditTest, TheLineBehindTheSelectionStays) {
    EXPECT_EQ(in("^one\ntwo\n|three"), "^    one\n    two\n|three");
}

TEST(CodeEditTest, TabFillsUpToTheNextPlace) {
    EXPECT_EQ(tab("|a"), "    |a");
    EXPECT_EQ(tab("ab|c"), "ab  |c");
    EXPECT_EQ(tab("\ta|"), "\ta   |");
    EXPECT_EQ(tab("ab|c", kTabs), "ab\t|c");
    EXPECT_EQ(tab("a^bc|d"), "a   |d");
}

TEST(CodeEditTest, ANewLineBeginsAsTheOneBefore) {
    const auto enter = [](const std::string& marked) {
        return after(marked, [](EditedText& text) { break_line_with_indent(text); });
    };
    EXPECT_EQ(enter("\t  one|"), "\t  one\n\t  |");
    EXPECT_EQ(enter("  one|two"), "  one\n  |two");
    EXPECT_EQ(enter("|"), "\n|");
    EXPECT_EQ(enter("    foo ^bar|"), "    foo \n    |");
    EXPECT_EQ(enter("  a\n\tb|\nc^"), "  a\n\tb\n\t|");
}

// A Python line keeps its block, a table its columns, and only spaces and tabs are an indentation.
TEST(CodeEditTest, ANewLineTakesNothingAway) {
    const auto enter = [](const std::string& marked) {
        return after(marked, [](EditedText& text) { break_line_with_indent(text); });
    };
    EXPECT_EQ(enter("if a:\n|    body()"), "if a:\n\n|    body()");
    EXPECT_EQ(enter("  |  one"), "  \n  |  one");
    EXPECT_EQ(enter("a|\t\t\tb"), "a\n|\t\t\tb");
    EXPECT_EQ(enter("\fChapter|"), "\fChapter\n|");
    EXPECT_EQ(enter(" \f x|"), " \f x\n |");
    EXPECT_EQ(enter("a|\fb"), "a\n|\fb");
    EXPECT_EQ(enter("\u3000a|"), "\u3000a\n|");
}

TEST(CodeEditTest, ControlBackspaceTakesTheBlanksOrTheLineBreak) {
    bool done = false;
    const auto back = [&done](const std::string& marked, bool editable = true) {
        return after(marked,
                     [&](EditedText& text) { done = delete_back_to_line_start(text, editable); });
    };
    EXPECT_EQ(back("a\n    |b"), "a\n|b");
    EXPECT_TRUE(done);
    EXPECT_EQ(back("a\n|b"), "a|b");
    EXPECT_TRUE(done);
    EXPECT_EQ(back("a b|"), "a b|");
    EXPECT_FALSE(done);
    EXPECT_EQ(back("  ^ab|"), "  ^ab|");
    EXPECT_FALSE(done);
    EXPECT_EQ(back("a\n    |b", false), "a\n    |b");
}

TEST(CodeEditTest, LinesMoveAndStaySelected) {
    EXPECT_EQ(move("one|\ntwo\nthree", true), "two\n|one\n^three");
    const auto plain = [](std::string text) {
        text.erase(
            std::remove_if(text.begin(), text.end(), [](char c) { return c == '|' || c == '^'; }),
            text.end());
        return text;
    };
    EXPECT_EQ(plain(move("one|\ntwo\nthree", true)), "two\none\nthree");
    EXPECT_EQ(plain(move("one\ntwo\nthr|ee", false)), "one\nthree\ntwo");
    EXPECT_EQ(plain(move("^one\ntwo|\nthree", true)), "three\none\ntwo");
    EXPECT_EQ(plain(move("|one\ntwo", false)), "one\ntwo");
    EXPECT_EQ(plain(move("one\ntwo|", true)), "one\ntwo");
}

TEST(CodeEditTest, AWordChangesPlacesWithTheNext) {
    EXPECT_EQ(word("|one two", 1), "two one|");
    EXPECT_EQ(word("one t|wo;", -1), "|two^ one;");
    EXPECT_EQ(word("one|", 1), "one|");
    // What is selected reaches into the word before, up to its end.
    EXPECT_EQ(word("one t^wo| three", -1), "one t^wo| three");
}

TEST(CodeEditTest, ANumberCountsUpAndDown) {
    EXPECT_EQ(number("a = |9;", 1), "a = 10|;");
    EXPECT_EQ(number("a = |0;", -1), "a = -1|;");
    EXPECT_EQ(number("a = ^41|;", 1), "a = 42|;");
    EXPECT_EQ(number("wo|rd", 1), "wo|rd");
    EXPECT_EQ(number("|", 1), "|");
    EXPECT_EQ(number("^ +5|", -1), " +4|");
    EXPECT_EQ(number("^+0|", -1), "-1|");
}

TEST(CodeEditTest, ANumberMayHaveAnyLength) {
    EXPECT_EQ(number("|99999999999999999999 x", -1), "99999999999999999998| x");
    EXPECT_EQ(number("|99999999999999999999 x", 1), "100000000000000000000| x");
    EXPECT_EQ(number("100000000000000000000|", -1), "99999999999999999999|");
    EXPECT_EQ(number("-9223372036854775808|", -1), "-9223372036854775809|");
    EXPECT_EQ(number("-100|", 1), "-99|");
}

TEST(CodeEditTest, TheSignIsSeenFromEverywhereInTheNumber) {
    for (const char* text : {"x = |-15", "x = -|15", "x = -1|5", "x = -15|"}) {
        EXPECT_EQ(number(text, -1), "x = -16|") << text;
        EXPECT_EQ(number(text, 1), "x = -14|") << text;
    }
    EXPECT_EQ(number("(-1|)", 1), "(0|)");
    // No sign: a date, and what is taken away.
    EXPECT_EQ(number("2026-12-|28", -1), "2026-12-27|");
    EXPECT_EQ(number("a[i]-1|", 1), "a[i]-2|");
}

TEST(CodeEditTest, ANumberFilledUpWithZerosKeepsItsWidth) {
    EXPECT_EQ(number("|007", -1), "006|");
    EXPECT_EQ(number("|099", 1), "100|");
    EXPECT_EQ(number("|010", -1), "009|");
    EXPECT_EQ(number("|999", 1), "1000|");
    EXPECT_EQ(number("|000", -1), "-001|");
    EXPECT_EQ(number("-001|", 1), "000|");
}

TEST(CodeEditTest, ColumnsAreAsWideAsTheTabs) {
    after("a\tb\t|c", [](EditedText& text) {
        const int at = text.selection().cursor;
        EXPECT_EQ(visual_column(text, at, 4), 8);
        EXPECT_EQ(visual_column(text, at, 8), 16);
    });
}

} // namespace
