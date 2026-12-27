// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of a text that changes: after every edit it stands as if it had been read from the start.

#include <gtest/gtest.h>

#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "core/highlight_text.h"
#include "language_test_util.h"

namespace {

using namespace vermilion;

const std::function<bool()> kAlways = [] { return true; };

std::vector<std::string> lines_of(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        lines.push_back(line);
    }
    lines.emplace_back();
    return lines;
}

std::string look_of(HighlightText& text, int line) {
    LineLooks looks;
    text.looks(line, &looks);
    std::string out;
    for (const auto& part : looks.looks) {
        out += std::to_string(part.start) + "-" + std::to_string(part.end) + "=";
        for (const std::string& style : text.highlighter().styles(part.look)) {
            out += style + ">";
        }
    }
    return out;
}

TEST(HighlightTextTest, ReadsOnAsFarAsItIsAsked) {
    std::vector<std::string> lines(100, "int a;");
    HighlightText text(test::all_languages().highlighter("c"), 100,
                       [&](int line) { return lines[static_cast<std::size_t>(line)]; });
    EXPECT_EQ(text.known(), 1);
    text.read_past(10, kAlways);
    EXPECT_EQ(text.known(), 11);
    int asked = 0;
    text.read_past(99, [&] { return ++asked < 5; });
    EXPECT_EQ(text.known(), 16);
    EXPECT_FALSE(text.complete());
    text.read_past(99, kAlways);
    EXPECT_TRUE(text.complete());
}

TEST(HighlightTextTest, AnEditIsReadOnlyAsFarAsItReaches) {
    std::vector<std::string> lines(1000, "int a;");
    int read = 0;
    HighlightText text(test::all_languages().highlighter("c"), 1000, [&](int line) {
        ++read;
        return lines[static_cast<std::size_t>(line)];
    });
    text.read_past(999, kAlways);
    read = 0;
    lines[500] = "int b;";
    text.changed(500, 1, 1);
    text.read_past(999, kAlways);
    EXPECT_TRUE(text.complete());
    EXPECT_LE(read, 2);
    lines[500] = "/* open";
    text.changed(500, 1, 1);
    text.read_past(999, kAlways);
    EXPECT_GE(read, 490);
}

TEST(HighlightTextTest, WhatHasToBeShownAgain) {
    std::vector<std::string> lines(20, "int a;");
    HighlightText text(test::all_languages().highlighter("c"), 20,
                       [&](int line) { return lines[static_cast<std::size_t>(line)]; });
    text.read_past(19, kAlways);
    for (int line = 0; line < 20; ++line) {
        EXPECT_TRUE(text.bare(line));
        EXPECT_TRUE(text.stale(line));
        text.set_shown(line);
        EXPECT_FALSE(text.stale(line));
    }
    lines[5] = "/*";
    lines[10] = "*/";
    text.changed(5, 1, 1);
    text.changed(10, 1, 1);
    text.read_past(19, kAlways);
    for (int line = 0; line < 20; ++line) {
        EXPECT_EQ(text.stale(line), line >= 5 && line <= 10) << line;
        EXPECT_FALSE(text.bare(line));
    }
    text.nothing_shown();
    EXPECT_TRUE(text.stale(0));
    EXPECT_TRUE(text.bare(0));
}

TEST(HighlightTextTest, TheLinesThatAnEditReachesAreTold) {
    std::vector<std::string> lines(20, "int a;");
    lines[12] = "*/";
    HighlightText text(test::all_languages().highlighter("c"), 20,
                       [&](int line) { return lines[static_cast<std::size_t>(line)]; });
    text.read_past(19, kAlways);
    int first = 0;
    int last = 0;
    EXPECT_FALSE(text.take_reread(&first, &last)); // read for the first time
    lines[5] = "/*";
    text.changed(5, 1, 1);
    text.read_past(19, kAlways);
    ASSERT_TRUE(text.take_reread(&first, &last));
    EXPECT_EQ(first, 6);
    EXPECT_EQ(last, 13);
    EXPECT_FALSE(text.take_reread(&first, &last));
}

class HighlightEditsTest : public testing::TestWithParam<std::pair<const char*, const char*>> {};

TEST_P(HighlightEditsTest, EndsAsIfItHadBeenReadFromTheStart) {
    const auto [language, file] = GetParam();
    std::vector<std::string> lines =
        lines_of(test::read_whole(std::string(VERMILION_SAMPLE_DIR) + "/" + file));
    const auto highlighter = test::all_languages().highlighter(language);
    const auto line_text = [&](int line) { return lines[static_cast<std::size_t>(line)]; };
    HighlightText text(highlighter, static_cast<int>(lines.size()), line_text);
    std::mt19937 random(20261226);
    const auto below = [&](std::size_t n) { return static_cast<std::size_t>(random() % n); };
    const char* const pieces[] = {"/*", "*/", "\"", "'", "<!--", "-->", "{", "}",
                                  "`",  "#",  "\\", "x", "(",    ")",   "$", "<<EOF"};
    for (int edit = 0; edit < 150; ++edit) {
        const std::size_t first = below(lines.size());
        const auto at = lines.begin() + static_cast<std::ptrdiff_t>(first);
        std::size_t removed = 0;
        std::size_t added = 0;
        switch (below(4)) {
        case 0:
        case 1:
            *at = pieces[below(std::size(pieces))] + *at;
            removed = added = 1;
            break;
        case 2:
            added = 1 + below(3);
            lines.insert(at, added, lines[below(lines.size())]);
            break;
        default:
            removed = std::min(1 + below(3), lines.size() - 1 - first);
            lines.erase(at, at + static_cast<std::ptrdiff_t>(removed));
            break;
        }
        text.changed(static_cast<int>(first), static_cast<int>(removed), static_cast<int>(added));
        ASSERT_EQ(text.lines(), static_cast<int>(lines.size()));
        text.read_past(static_cast<int>(below(lines.size() * 2)), kAlways);
        HighlightText fresh(highlighter, static_cast<int>(lines.size()), line_text);
        fresh.read_past(text.known(), kAlways);
        for (int line = 0; line < text.known(); ++line) {
            ASSERT_EQ(look_of(text, line), look_of(fresh, line))
                << "after edit " << edit << ", line " << line << ": " << line_text(line);
        }
    }
}

INSTANTIATE_TEST_SUITE_P(Languages, HighlightEditsTest,
                         testing::Values(std::pair("c", "sample.c"), std::pair("js", "sample.js"),
                                         std::pair("html", "sample.html"),
                                         std::pair("sh", "sample.sh"),
                                         std::pair("python3", "sample.py"),
                                         std::pair("markdown", "sample.md")),
                         [](const auto& info) { return std::string(info.param.first); });

} // namespace
