// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the block around a line, on short pieces of several languages. No window and no display.

#include "flow/block_lines.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "text/own_text.h"

namespace {

using vermilion::block_around;
using vermilion::BlockLines;
using vermilion::OwnText;

// What is lit from each line of `text`: "first-last" with lines from 0, "-" for all of it.
std::vector<std::string> lit(const std::string& text,
                             const std::function<bool(int)>& inside = nullptr) {
    OwnText own;
    own.load(text);
    std::vector<std::string> all;
    for (int line = 0; line < own.state().lines() - 1; ++line) {
        const auto block = block_around(own, line, 4, inside);
        all.push_back(block ? std::to_string(block->first) + "-" + std::to_string(block->last)
                            : "-");
    }
    return all;
}
using Lit = std::vector<std::string>;

TEST(BlockLinesTest, AFunctionWithABlockInside) {
    EXPECT_EQ(lit("int a;\n"          // 0
                  "int f(int x) {\n"  // 1
                  "    int y = x;\n"  // 2
                  "    if (y) {\n"    // 3
                  "        go();\n"   // 4
                  "    } else {\n"    // 5
                  "        stay();\n" // 6
                  "    }\n"           // 7
                  "\n"                // 8
                  "    return y;\n"   // 9
                  "}\n"               // 10
                  "\n"                // 11
                  "int b;\n"),        // 12
              (Lit{"-", "1-10", "1-10", "3-5", "3-5", "5-7", "5-7", "5-7", "1-10", "1-10", "1-10",
                   "-", "-"}));
}

TEST(BlockLinesTest, ABraceOnALineOfItsOwn) {
    EXPECT_EQ(lit("void f()\n{\n\tif (x)\n\t{\n\t\ty();\n\t}\n\tz();\n}\nint a;\n"),
              (Lit{"0-7", "0-7", "2-5", "2-5", "2-5", "2-5", "0-7", "0-7", "-"}));
}

TEST(BlockLinesTest, PythonHasNothingThatCloses) {
    EXPECT_EQ(lit("import os\n"         // 0
                  "\n"                  // 1
                  "def f(x):\n"         // 2
                  "    for i in x:\n"   // 3
                  "        if i:\n"     // 4
                  "            go(i)\n" // 5
                  "# a note\n"          // 6
                  "        stay()\n"    // 7
                  "    return 1\n"      // 8
                  "\n"                  // 9
                  "print(f([]))\n"),    // 10
              (Lit{"-", "-", "2-8", "3-7", "4-5", "4-5", "3-7", "3-7", "2-8", "-", "-"}));
}

// A call with a bracket open is no block, and its lines belong to where it stands.
TEST(BlockLinesTest, AStatementOverSeveralLinesIsNone) {
    EXPECT_EQ(lit("int f(int a,\n"   // 0
                  "      int b) {\n" // 1
                  "    go(a,\n"      // 2
                  "       \"(\",\n"  // 3
                  "       b);\n"     // 4
                  "    return a;\n"  // 5
                  "}\n"              // 6
                  "go(1,\n"          // 7
                  "   2);\n"),       // 8
              (Lit{"0-6", "0-6", "0-6", "0-6", "0-6", "0-6", "0-6", "-", "-"}));
}

// But a function that is handed on in the middle of one is.
TEST(BlockLinesTest, AFunctionInsideAStatement) {
    EXPECT_EQ(lit("describe('x', () => {\n" // 0
                  "  it('y', () => {\n"     // 1
                  "    go();\n"             // 2
                  "  });\n"                 // 3
                  "  stay();\n"             // 4
                  "});\n"                   // 5
                  "run(a,\n"                // 6
                  "    [this] { // now\n"   // 7
                  "        go();\n"         // 8
                  "    });\n"),             // 9
              (Lit{"0-5", "1-3", "1-3", "1-3", "0-5", "0-5", "6-9", "6-9", "6-9", "6-9"}));
}

TEST(BlockLinesTest, OtherLanguages) {
    // JSON
    EXPECT_EQ(lit("{\n  \"a\": [\n    1,\n    2\n  ],\n  \"b\": 3\n}\n"),
              (Lit{"0-6", "1-4", "1-4", "1-4", "1-4", "0-6", "0-6"}));
    // HTML
    EXPECT_EQ(lit("<ul>\n  <li>\n    a\n  </li>\n  <li>b</li>\n</ul>\n<p>c</p>\n"),
              (Lit{"0-5", "1-3", "1-3", "1-3", "0-5", "0-5", "-"}));
    // A shell script and Ruby
    EXPECT_EQ(lit("if a; then\n  b\nfi\nwhile c; do\n  d\ndone\necho e\n"),
              (Lit{"0-2", "0-2", "0-2", "3-5", "3-5", "3-5", "-"}));
    EXPECT_EQ(lit("def a\n  b\nend\nending = 1\n"), (Lit{"0-2", "0-2", "0-2", "-"}));
    // YAML
    EXPECT_EQ(lit("a:\n  b: 1\n  c:\n    d: 2\ne: 3\n"), (Lit{"0-3", "0-3", "2-3", "2-3", "-"}));
    // Lisp: indentation alone
    EXPECT_EQ(lit("(defun f (x)\n  (let ((y 1))\n    (g y))\n  x)\n(f 1)\n"),
              (Lit{"0-3", "1-2", "1-2", "0-3", "-"}));
    // Words
    EXPECT_EQ(lit("One line.\n\nAnother one, and\nits end.\n"), (Lit{"-", "-", "-", "-"}));
}

TEST(BlockLinesTest, WhatPassesOverABlock) {
    // The preprocessor in the first column, and a string over several lines.
    const std::string text = "void f() {\n"   // 0
                             "    a();\n"     // 1
                             "#ifdef X\n"     // 2
                             "    b = R\"(\n" // 3
                             "in it\n"        // 4
                             ")\";\n"         // 5
                             "#endif\n"       // 6
                             "    c();\n"     // 7
                             "}\n"            // 8
                             "int d;\n";      // 9
    EXPECT_EQ(lit(text, [](int line) { return line == 4 || line == 5; }),
              (Lit{"0-8", "0-8", "0-8", "0-8", "0-8", "0-8", "0-8", "0-8", "0-8", "-"}));
}

TEST(BlockLinesTest, OddTexts) {
    EXPECT_EQ(lit(""), Lit{});
    EXPECT_EQ(lit("\n\n"), (Lit{"-", "-"}));
    EXPECT_EQ(lit("    a\n    b\n"), (Lit{"-", "-"})); // nothing begins it
    EXPECT_EQ(lit("a\n  b\n"), (Lit{"0-1", "0-1"}));
    EXPECT_EQ(lit("}\n)\n"), (Lit{"-", "-"}));
    EXPECT_EQ(lit("f((((\n  g((((\n"), (Lit{"0-1", "0-1"}));
}

// A block that ends out of reach is not found, and a long text costs no more than that.
TEST(BlockLinesTest, ItLooksOnlySoFar) {
    std::string text = "f {\n";
    for (int i = 0; i < 3 * vermilion::kBlockReach; ++i) {
        text += "  a\n";
    }
    text += "}\n";
    OwnText own;
    own.load(text);
    EXPECT_FALSE(block_around(own, 0, 4).has_value());
    EXPECT_FALSE(block_around(own, 10, 4).has_value());
    EXPECT_FALSE(block_around(own, 7000, 4).has_value());
    own.replace(own.line_start(4000), own.line_start(3 * vermilion::kBlockReach), "");
    EXPECT_EQ(block_around(own, 10, 4), (BlockLines{0, 4001}));
}

// Whatever the text: it ends, and what it finds is around the line.
TEST(BlockLinesTest, AnyLinesAtAll) {
    unsigned random = 1;
    const auto next = [&random](unsigned below) {
        random = random * 1103515245U + 12345U;
        return (random >> 16U) % below;
    };
    const char* const words[] = {"a", "{",  "}", "f(", ")",  "});", "x: [",
                                 "]", "\"", "#", "",   "(b", "end"};
    for (int round = 0; round < 2000; ++round) {
        std::string text;
        for (unsigned lines = next(14); lines > 0; --lines) {
            text += std::string(next(4) * 2, ' ') + words[next(13)] + "\n";
        }
        OwnText own;
        own.load(text);
        for (int line = 0; line < own.state().lines(); ++line) {
            const auto block = block_around(own, line, 4);
            if (block) {
                ASSERT_LE(0, block->first) << text;
                ASSERT_LE(block->first, block->last) << text;
                ASSERT_LT(block->last, own.state().lines()) << text;
                ASSERT_LE(block->first, line) << text << line;
            }
        }
    }
}

} // namespace
