// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the editing commands of a code view: indenting, new lines, moving lines and words, and
// counting numbers up and down.

#include "ui/code_edit.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <string>

#include "marked_text.h"

namespace {

using namespace vermilion::ui;
using vermilion::test::after;

constexpr IndentUnit kSpaces{4, true};
constexpr IndentUnit kTabs{4, false};

std::string in(const std::string& text, const IndentUnit& unit = kSpaces) {
    return after(text, [&](GtkTextBuffer* buffer) { indent_lines(buffer, unit); });
}
std::string out(const std::string& text, const IndentUnit& unit = kSpaces) {
    return after(text, [&](GtkTextBuffer* buffer) { unindent_lines(buffer, unit); });
}
std::string tab(const std::string& text, const IndentUnit& unit = kSpaces) {
    return after(text, [&](GtkTextBuffer* buffer) { insert_indent(buffer, unit); });
}
std::string move(const std::string& text, bool down) {
    return after(text, [&](GtkTextBuffer* buffer) { move_lines(buffer, down); });
}
std::string word(const std::string& text, int step) {
    return after(text, [&](GtkTextBuffer* buffer) { move_word(buffer, step); });
}
std::string number(const std::string& text, int step) {
    return after(text, [&](GtkTextBuffer* buffer) { change_number(buffer, step); });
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
    const auto enter = [](const std::string& text) {
        return after(text, [](GtkTextBuffer* buffer) { break_line_with_indent(buffer); });
    };
    EXPECT_EQ(enter("\t  one|"), "\t  one\n\t  |");
    EXPECT_EQ(enter("  one|two"), "  one\n  |two");
    EXPECT_EQ(enter(" |  one"), " \n |one");
    EXPECT_EQ(enter("|"), "\n|");
}

TEST(CodeEditTest, ControlBackspaceTakesTheBlanksOrTheLineBreak) {
    bool done = false;
    const auto back = [&done](const std::string& text, bool editable = true) {
        return after(text, [&](GtkTextBuffer* buffer) {
            done = delete_back_to_line_start(buffer, editable);
        });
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
}

TEST(CodeEditTest, ANumberCountsUpAndDown) {
    EXPECT_EQ(number("a = |9;", 1), "a = 10|;");
    EXPECT_EQ(number("a = |0;", -1), "a = -1|;");
    EXPECT_EQ(number("a = ^41|;", 1), "a = 42|;");
    EXPECT_EQ(number("wo|rd", 1), "wo|rd");
}

TEST(CodeEditTest, ColumnsAreAsWideAsTheTabs) {
    after("a\tb\t|c", [](GtkTextBuffer* buffer) {
        GtkTextIter at;
        gtk_text_buffer_get_iter_at_mark(buffer, &at, gtk_text_buffer_get_insert(buffer));
        EXPECT_EQ(visual_column(at, 4), 8);
        EXPECT_EQ(visual_column(at, 8), 16);
    });
}

} // namespace
