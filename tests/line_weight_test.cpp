// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the weight of lines, against what they took in the editor (0.10.0).

#include "core/line_weight.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "core/diff_source.h"
#include "core/open_messages.h"
#include "core/text_scan.h"

namespace {

using vermilion::heaviest_line;
using vermilion::kDefaultLongLineLimit;
using vermilion::OpenWarning;
using vermilion::ScanResult;

std::string times(const std::string& piece, std::size_t count) {
    std::string text;
    for (std::size_t i = 0; i < count; ++i) {
        text += piece;
    }
    return text;
}

ScanResult scan_of(const std::string& bytes) {
    vermilion::TextScanner scanner;
    scanner.feed(bytes.data(), bytes.size());
    ScanResult scan = scanner.finish();
    scan.bytes = std::make_shared<const std::string>(bytes);
    vermilion::weigh_lines(scan);
    return scan;
}

OpenWarning asked(const std::string& bytes) {
    return vermilion::open_warning(scan_of(bytes), kDefaultLongLineLimit);
}

TEST(LineWeight, WhatStoppedTheEditorIsAskedAbout) {
    EXPECT_EQ(asked("e" + times("\u0301", 349998)), OpenWarning::HeavyLine);       // 62 s
    EXPECT_EQ(asked(times("a\u05e9\u4e2d\u0e01", 25000)), OpenWarning::HeavyLine); // 25 s
    EXPECT_EQ(asked(times("\t", 40000)), OpenWarning::HeavyLine);                  // 24 s
    EXPECT_EQ(asked(times("12\t", 20000)), OpenWarning::HeavyLine);                // 10 s
    EXPECT_EQ(asked(times("a\U0001D4B3", 20000)), OpenWarning::HeavyLine);         // 6 s
    EXPECT_EQ(asked(times("\u0627\u0644 12 ", 20000)), OpenWarning::HeavyLine);    // 8 s
    EXPECT_EQ(asked("short\n" + times("\t", 40000) + "\r\nshort"), OpenWarning::HeavyLine);
}

TEST(LineWeight, WhatTheEditorBearsIsNot) {
    for (const std::string& line :
         {times("a", 340000), times("word ", 68000), times("\u4e2d", 300000),
          times("e\u0301", 170000), times("{\"k\":12,\"v\":\"x\u00e9\"},", 15000),
          times("\u0915\u094d\u0937\u093f ", 40000), times("\t", 9000), times("12\t", 5000),
          times("a\u05e9", 5000), times("\u65e5\u672c\u306e\u6587\u7ae0\u3067\u30ab\u30bf", 40000),
          "e" + times("\u0301", 40000), times(times("\t", 100) + "\n", 5000)}) {
        EXPECT_EQ(asked(line), OpenWarning::None) << line.substr(0, 20);
    }
}

TEST(LineWeight, WordWrapHasAWeightOfItsOwn) {
    EXPECT_GT(heaviest_line(times("e\u0301", 170000)).wrapped, kDefaultLongLineLimit); // 24 to 51 s
    EXPECT_LT(heaviest_line(times("e\u0301", 40000)).wrapped, kDefaultLongLineLimit);  // 1.4 s
    EXPECT_LT(heaviest_line(times("a", 340000)).wrapped, kDefaultLongLineLimit);
    EXPECT_LT(heaviest_line(times("\u0915\u094d\u0937\u093f ", 40000)).wrapped,
              kDefaultLongLineLimit);
    ScanResult scan = scan_of(times("e\u0301", 170000));
    EXPECT_EQ(vermilion::reload_warning(scan, kDefaultLongLineLimit, false), OpenWarning::None);
    EXPECT_EQ(vermilion::reload_warning(scan, kDefaultLongLineLimit, false, std::nullopt, true),
              OpenWarning::HeavyLine);
}

TEST(LineWeight, BytesThatAreNoTextWeighLikeLetters) {
    const std::string bytes = times("\xff\xfe\x80 a", 2000);
    EXPECT_EQ(heaviest_line(bytes).shown, bytes.size());
    EXPECT_EQ(heaviest_line(times("a", 350000)).shown, 350000U) << "a plain line weighs its length";
    EXPECT_EQ(heaviest_line("").shown, 0U);
    EXPECT_EQ(heaviest_line("a\tb\n").shown, 0U) << "too short to matter";
}

// GUI-5 of 0.10.0: read as UTF-16, the line breaks are gone.
TEST(LineWeight, AnotherEncodingMakesOtherLines) {
    ScanResult scan = scan_of(times("int a = 1; /* x */ \u00e9\n", 100000));
    EXPECT_EQ(vermilion::open_warning(scan, kDefaultLongLineLimit), OpenWarning::None);
    vermilion::weigh_lines_as(scan, vermilion::TextEncoding::Utf16Le);
    EXPECT_GT(scan.longest_line, 1000000U);
    EXPECT_EQ(vermilion::open_warning(scan, kDefaultLongLineLimit), OpenWarning::LongLine);
}

TEST(LineWeight, TheQuestions) {
    const vermilion::OpenQuestion open =
        vermilion::open_question("a.tsv", OpenWarning::HeavyLine, ScanResult{});
    EXPECT_EQ(open.message, "\u201ca.tsv\u201d has a line that takes long to display.");
    EXPECT_EQ(open.detail, "Many tabs, piled accents or mixed scripts on one line can make the "
                           "editor slow or stop responding.");
    EXPECT_EQ(vermilion::wrap_question("a.tsv").message,
              "\u201ca.tsv\u201d has a line that takes long to wrap.");
}

TEST(LineWeight, ACompareOfSuchALineIsRefused) {
    const std::string line = times("\t", 40000);
    EXPECT_EQ(vermilion::side_from_file(line, kDefaultLongLineLimit).problem,
              vermilion::SideProblem::HeavyLine);
    EXPECT_EQ(vermilion::side_from_text(line, {}, false, kDefaultLongLineLimit).problem,
              vermilion::SideProblem::HeavyLine);
}

} // namespace
