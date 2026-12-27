// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of one line: what stays open for the next, limits, and lines that no file would hold.

#include <gtest/gtest.h>

#include <chrono>
#include <string>

#include "core/highlight_line.h"
#include "core/language_reader.h"
#include "language_test_util.h"

namespace {

using namespace vermilion;

LineLooks read(LineHighlighter& highlighter, const std::string& line, LineState* state,
               bool first = false) {
    LineLooks looks;
    *state = highlighter.read(line, *state, first, &looks);
    return looks;
}

// A language of one file, whose definitions are `body`.
std::unique_ptr<LineHighlighter> language_of(const std::string& body) {
    const std::string text =
        "<language id=\"x\" name=\"X\" version=\"2.0\"><styles><style id=\"a\" name=\"A\"/>"
        "<style id=\"b\" name=\"B\"/></styles><definitions>" +
        body + "</definitions></language>";
    auto language = read_language("x", [&](const std::string& id) -> std::optional<std::string> {
        return id == "x" ? std::optional<std::string>(text) : std::nullopt;
    });
    EXPECT_TRUE(language.is_ok()) << (language.is_ok() ? "" : language.error().message);
    return language.is_ok() ? std::make_unique<LineHighlighter>(language.value()) : nullptr;
}

TEST(HighlightLineTest, ACommentGoesOnUntilItEnds) {
    const auto c = test::all_languages().highlighter("c");
    LineState state = kFirstLine;
    LineLooks looks = read(*c, "int a; /* one", &state, true);
    const LineState open = state;
    EXPECT_NE(open, kFirstLine);
    looks = read(*c, "two", &state);
    EXPECT_EQ(state, open);
    ASSERT_EQ(looks.looks.size(), 1u);
    EXPECT_EQ(looks.looks[0].start, 0);
    EXPECT_EQ(looks.looks[0].end, 4); // and its line break
    EXPECT_EQ(c->styles(looks.looks[0].look), std::vector<std::string>{"c:comment"});
    ASSERT_EQ(looks.classes.size(), 1u);
    EXPECT_EQ(looks.classes[0].classes, kClassComment);
    looks = read(*c, "three */ return;", &state);
    EXPECT_EQ(state, kFirstLine);
    ASSERT_GE(looks.looks.size(), 2u);
    EXPECT_EQ(c->styles(looks.looks.back().look), std::vector<std::string>{"c:keyword"});
}

TEST(HighlightLineTest, TheSameContextsAreTheSameNumber) {
    const auto js = test::all_languages().highlighter("js");
    LineState one = kFirstLine;
    LineState other = kFirstLine;
    read(*js, "f({ a: [", &one);
    read(*js, "g({ bcd: [", &other);
    EXPECT_EQ(one, other);
    read(*js, "`text ${", &other);
    EXPECT_NE(one, other);
}

TEST(HighlightLineTest, AnEmptyLineAndOneOfOddBytes) {
    for (const char* id : {"c", "html", "markdown", "sh", "python3"}) {
        const auto highlighter = test::all_languages().highlighter(id);
        LineState state = kFirstLine;
        EXPECT_TRUE(read(*highlighter, "", &state, true).looks.empty()) << id;
        read(*highlighter, std::string("a\0b\x01\x7f", 5), &state);
        read(*highlighter, "\r\f\v\xe2\x80\xa8 x", &state);
    }
}

// The outermost context is the language itself: nothing would be open without it. Ends of every
// kind that a file can give it, and children that want to end what is around them.
TEST(HighlightLineTest, NothingEndsTheLanguageItself) {
    const std::string child =
        "<include><context id=\"in\" style-ref=\"a\" end-parent=\"true\"><match>b</match></context>"
        "<context id=\"deep\" end-parent=\"true\"><start>\\(</start><end>\\)</end><include>"
        "<context id=\"deeper\" end-parent=\"true\"><match>c</match></context></include></context>"
        "</include>";
    for (const std::string& ends :
         {std::string("<start>;</start><end>$</end>"), std::string("<start>;</start><end>x</end>"),
          std::string("<start>(;)</start><end>\\%{1@start}</end>"),
          std::string("<start></start><end></end>")}) {
        for (const char* more : {"", " end-at-line-end=\"true\"", " extend-parent=\"false\"",
                                 " end-parent=\"true\"", " once-only=\"true\""}) {
            const auto x = language_of("<context id=\"x\"" + std::string(more) + ">" + ends +
                                       child + "</context>");
            ASSERT_NE(x, nullptr) << ends << more;
            LineState state = kFirstLine;
            bool first = true;
            for (const char* line : {"", "x", "a;b", "(b", "c)", "x(c;x", ""}) {
                const LineLooks looks = read(*x, line, &state, first);
                first = false;
                if (std::string(line) == "a;b") {
                    EXPECT_EQ(looks.looks.size(), 1u) << ends << more; // still coloured
                }
            }
        }
    }
}

TEST(HighlightLineTest, ALineThatTakesTooLongKeepsWhatWasFound) {
    // Each "a" that matches has looked through all of the rest first: minutes for the whole line.
    const auto highlighter = language_of(
        "<context id=\"x\"><include><context id=\"w\" style-ref=\"a\"><match>word</match></context>"
        "<context id=\"s\" style-ref=\"b\"><match>a(?=.*$)(?=.*a?$)</match></context>"
        "</include></context>");
    ASSERT_NE(highlighter, nullptr);
    LineState state = kFirstLine;
    const auto began = std::chrono::steady_clock::now();
    const LineLooks looks = read(*highlighter, "word " + std::string(300000, 'a'), &state, true);
    EXPECT_GT(std::chrono::steady_clock::now() - began, std::chrono::milliseconds(150));
    EXPECT_LT(std::chrono::steady_clock::now() - began, std::chrono::milliseconds(1500));
    EXPECT_TRUE(looks.gave_up);
    ASSERT_FALSE(looks.looks.empty());
    EXPECT_EQ(looks.looks[0].end, 4);
    LineState next = state;
    EXPECT_FALSE(read(*highlighter, "word", &next).looks.empty());
}

TEST(HighlightLineTest, ContextsInsideEachOtherWithoutEnd) {
    const auto highlighter = language_of(
        "<context id=\"x\"><include><context id=\"p\" style-ref=\"a\"><start>\\(</start>"
        "<end>\\)</end><include><context ref=\"p\"/></include></context></include></context>");
    ASSERT_NE(highlighter, nullptr);
    LineState state = kFirstLine;
    read(*highlighter, std::string(100000, '('), &state, true);
    const LineState deep = state;
    read(*highlighter, std::string(100000, '('), &state);
    EXPECT_EQ(state, deep); // no deeper than the limit
    read(*highlighter, std::string(100000, ')'), &state);
    EXPECT_EQ(state, kFirstLine);
}

// One search through the whole line, from each of its places to its end.
TEST(HighlightLineTest, ASearchThatFindsNothingStopsInTime) {
    const auto highlighter = test::all_languages().highlighter("ftl");
    LineState state = kFirstLine;
    const auto began = std::chrono::steady_clock::now();
    const LineLooks looks = read(*highlighter, std::string(340000, '-'), &state, true);
    EXPECT_LT(std::chrono::steady_clock::now() - began, std::chrono::milliseconds(1500));
    EXPECT_TRUE(looks.gave_up);
}

TEST(HighlightLineTest, AnEnormousLineHasTheLooksOfItsFirstParts) {
    const auto c = test::all_languages().highlighter("c");
    std::string line;
    for (int i = 0; i < 5000; ++i) {
        line += "int a; ";
    }
    LineState state = kFirstLine;
    const LineLooks looks = read(*c, line, &state, true);
    EXPECT_EQ(looks.looks.size(), LineLooks::kMostLooks);
    EXPECT_EQ(looks.looks.back().start, 7 * (static_cast<int>(LineLooks::kMostLooks) - 1));
}

// Every one has an end of its own, more of them than the store of patterns keeps.
TEST(HighlightLineTest, AnyNumberOfHereDocumentsEndWhereTheyShould) {
    const auto sh = test::all_languages().highlighter("sh");
    LineState state = kFirstLine;
    LineLooks looks;
    for (int i = 0; i < 6000; ++i) {
        const std::string name = "END" + std::to_string(i);
        state = sh->read("cat <<" + name, state, false, nullptr);
        ASSERT_NE(state, kFirstLine) << i;
        state = sh->read(name + "x if", state, false, nullptr);
        ASSERT_NE(state, kFirstLine) << i;
        state = sh->read(name, state, false, nullptr);
        ASSERT_EQ(state, kFirstLine) << i;
    }
    // Back in the first one, whose patterns are long gone.
    state = sh->read("cat <<END0", kFirstLine, false, nullptr);
    state = sh->read("END1", state, false, nullptr);
    EXPECT_NE(state, kFirstLine);
    EXPECT_EQ(sh->read("END0", state, false, nullptr), kFirstLine);
}

TEST(HighlightLineTest, AMatchWithoutLengthDoesNotHoldItUp) {
    const auto highlighter = language_of(
        "<context id=\"x\"><include><context id=\"e\" style-ref=\"a\"><match>b*</match></context>"
        "<context id=\"n\" style-ref=\"b\"><start>(?=c)</start><end>(?=c)</end></context>"
        "</include></context>");
    ASSERT_NE(highlighter, nullptr);
    LineState state = kFirstLine;
    const LineLooks looks = read(*highlighter, "aabbcc", &state, true);
    ASSERT_FALSE(looks.looks.empty());
    EXPECT_EQ(looks.looks[0].start, 2);
    EXPECT_EQ(looks.looks[0].end, 4);
}

} // namespace
