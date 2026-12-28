// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the cursor's moves in a text laid out with the made-up measure.

#include "text/cursor_moves.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <random>
#include <string>
#include <string_view>

#include "made_up_measure.h"

namespace {

using vermilion::CursorMoves;
using vermilion::LineRoom;
using vermilion::OwnText;
using vermilion::TextLayout;
using vermilion::TextSelection;

struct Page {
    explicit Page(std::string_view start, double width = 1000)
        : layout((text.load(start), text), LineRoom{width, 40, true},
                 [](std::string_view line, int) { return vermilion::test::measured(line); }) {}
    int cursor() const { return text.selection().cursor; }
    void put(int anchor, int cursor) { text.select({anchor, cursor}); }

    OwnText text;
    TextLayout layout;
    CursorMoves moves{text, layout};
};

TEST(CursorMovesTest, LeftAndRightGoAsTheEyeSees) {
    Page page("ab\ncd^e");
    for (const int place : {1, 2, 3, 4, 6, 7, 7}) { // over the line's end, and a joined letter
        page.moves.sideways(1, false);
        EXPECT_EQ(page.cursor(), place);
    }
    for (const int place : {6, 4, 3, 2, 1, 0, 0}) {
        page.moves.sideways(-1, false);
        EXPECT_EQ(page.cursor(), place);
    }
    Page turned("ABC");
    turned.moves.sideways(-1, false);
    EXPECT_EQ(turned.cursor(), 1);
    turned.moves.sideways(1, false);
    EXPECT_EQ(turned.cursor(), 0);
}

TEST(CursorMovesTest, ASelectionIsLeftAtTheEdgeOnThatSide) {
    Page page("abc def ABCDE");
    page.put(5, 2);
    page.moves.sideways(1, false);
    EXPECT_EQ(page.cursor(), 5);
    page.put(5, 2);
    page.moves.sideways(-1, false);
    EXPECT_EQ(page.text.selection(), (TextSelection{2, 2}));
    page.put(5, 2);
    page.moves.sideways(1, true);
    EXPECT_EQ(page.text.selection(), (TextSelection{5, 3}));
    // In text that runs to the left the first place is the right edge.
    page.put(9, 11);
    page.moves.sideways(1, false);
    EXPECT_EQ(page.cursor(), 9);
}

TEST(CursorMovesTest, UpAndDownKeepToTheirPlaceInTheRow) {
    Page page("abcdefgh\nab\nabcdefgh");
    page.put(6, 6);
    page.moves.by_rows(1, false);
    EXPECT_EQ(page.cursor(), 11);
    page.moves.by_rows(1, false);
    EXPECT_EQ(page.cursor(), 18);
    page.moves.by_rows(-2, true);
    EXPECT_EQ(page.text.selection(), (TextSelection{18, 6}));
    // Another move in between, and it begins anew.
    page.put(6, 6);
    page.moves.by_rows(1, false);
    page.moves.sideways(-1, false);
    page.moves.by_rows(1, false);
    EXPECT_EQ(page.cursor(), 13);
    // At the ends of the text to its ends.
    page.moves.by_rows(1, false);
    EXPECT_EQ(page.cursor(), page.text.characters());
    page.put(3, 3);
    page.moves.by_rows(-1, false);
    EXPECT_EQ(page.cursor(), 0);
}

TEST(CursorMovesTest, HomeAndEndAreThoseOfTheRow) {
    Page page("abc def ghi", 70); // "abc def " and "ghi"
    page.put(5, 5);
    page.moves.to_row_end(false);
    EXPECT_EQ(page.cursor(), 7);
    page.moves.to_row_start(true);
    EXPECT_EQ(page.text.selection(), (TextSelection{7, 0}));
    page.put(9, 9);
    page.moves.to_row_start(false);
    EXPECT_EQ(page.cursor(), 8);
    page.moves.to_row_end(false);
    EXPECT_EQ(page.cursor(), 11);
}

TEST(CursorMovesTest, FoldedLinesArePassedOver) {
    Page page("ab\nhidden\ncd");
    page.layout.hide(1, 2);
    page.put(2, 2);
    page.moves.sideways(1, false);
    EXPECT_EQ(page.cursor(), 10);
    page.moves.sideways(-1, false);
    EXPECT_EQ(page.cursor(), 2);
    page.moves.by_rows(1, false);
    EXPECT_EQ(page.cursor(), 12);
}

TEST(CursorMovesTest, WhereTheDirectionChangesTheEyeIsFollowed) {
    Page page("ab ABC cd"); // seen as: ab CBA cd
    for (const int place : {1, 2, 5, 4, 3, 7, 8, 9, 9}) {
        page.moves.sideways(1, false);
        EXPECT_EQ(page.cursor(), place);
    }
}

// Whatever is written: each step to the right goes on in its row, or to the next one, until the
// text ends; where nothing is turned, each can be taken back.
TEST(CursorMovesTest, EveryStepGoesOn) {
    for (unsigned seed = 0; seed < 600; ++seed) {
        std::mt19937 random(seed);
        const bool plain = seed % 2 == 0;
        std::string text(random() % 80, ' ');
        for (char& c : text) {
            c = "abc de^\n\tABC 1"[random() % (plain ? 9 : 14)];
        }
        Page page(text, 60 + random() % 100);
        SCOPED_TRACE("seed " + std::to_string(seed) + ": " + text);
        const auto rows_above = [&page](int place) {
            const TextLayout::Row row = page.layout.row_of(place);
            return page.layout.rows_above(row.line) + row.row;
        };
        for (int before = -1; before != page.cursor();) {
            before = page.cursor();
            page.moves.sideways(1, false);
            const int there = page.cursor();
            if (there == before) {
                break;
            }
            const std::int64_t rows = rows_above(there) - rows_above(before);
            ASSERT_TRUE(rows == 1 ||
                        (rows == 0 && page.layout.x_of(there) > page.layout.x_of(before)));
            if (plain) {
                page.moves.sideways(-1, false);
                ASSERT_EQ(page.cursor(), before);
                page.put(there, there);
            }
        }
        ASSERT_EQ(rows_above(page.cursor()), page.layout.rows() - 1);
        for (int line = 0; line < page.layout.lines(); ++line) {
            page.layout.line(line);
        }
        const std::int64_t rows = page.layout.rows();
        for (std::int64_t i = 0; i < rows; ++i) {
            page.moves.by_rows(-1, false);
        }
        ASSERT_EQ(page.cursor(), 0);
    }
}

} // namespace
