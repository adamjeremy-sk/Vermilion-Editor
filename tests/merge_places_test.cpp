// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests that the places of a merge stay with their lines while the text is edited.

#include "flow/merge_places.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "flow/code_edit.h"
#include "plain_text.h"
#include "text/own_text.h"

namespace {

using vermilion::DiffPlace;
using vermilion::MergePlaces;

struct Case {
    int from;
    int to;
    const char* with;
    std::size_t first; // the lines of the place afterwards
    std::size_t behind;
};

// The place is "two\nthree\n", the characters 4 to 14.
TEST(MergePlacesTextTest, APlaceStaysWithItsLines) {
    const Case cases[] = {
        {0, 0, "zero\n", 2, 4},                          // a line before it
        {4, 4, "new\n", 2, 4},                           // so is one pasted at its start
        {4, 4, "n", 1, 3},                               // what is typed there is in it
        {4, 4, "\n", 1, 4},     {14, 14, "new\n", 1, 3}, // one typed right below is not
        {8, 8, "new\n", 1, 4},  {8, 14, "", 1, 2},
        {0, 4, "", 0, 2},       {3, 4, "", 0, 2}, // its first line joins the one before
        {0, 19, "", 0, 0},
    };
    for (const Case& one : cases) {
        PlainText text("one\ntwo\nthree\nfour\n");
        MergePlaces places(text);
        places.set(std::make_shared<const std::string>("one\n2\nfour\n"), text.all(),
                   {DiffPlace{1, 2, 1, 3}});
        text.replace(one.from, one.to, one.with);
        const std::vector<DiffPlace> now = places.now(text.all());
        ASSERT_EQ(now.size(), 1u);
        EXPECT_EQ(now[0].a_begin, 1u);
        EXPECT_EQ(now[0].b_begin, one.first) << one.from << " to " << one.to << one.with;
        EXPECT_EQ(now[0].b_end, one.behind) << one.from << " to " << one.to << one.with;
    }
}

// Tab on very many lines works in blocks, and every line's change is told all the same: the places
// were at the first line of their block, and one of them counted as decided.
TEST(MergePlacesTextTest, PlacesAmongManyLinesStayWhereTheyAre) {
    std::string mine;
    std::string theirs;
    for (int i = 0; i < 25000; ++i) {
        mine += i == 100 ? "mine here\n" : i == 200 ? "mine two\n" : "";
        theirs += i == 200 ? "theirs two\n" : "";
        mine += "line\n";
        theirs += "line\n";
    }
    vermilion::OwnText text;
    text.load(mine);
    MergePlaces places(text);
    places.set(std::make_shared<const std::string>(theirs), mine,
               {DiffPlace{100, 100, 100, 101}, DiffPlace{200, 201, 201, 202}});
    text.select({0, text.characters()});
    vermilion::indent_lines(text, {4, true});
    for (const bool undone : {false, true}) {
        const std::vector<DiffPlace> now = places.now(text.all());
        ASSERT_EQ(now.size(), 2U);
        EXPECT_EQ(now[0].b_begin, 100U);
        EXPECT_EQ(now[0].b_end, 101U);
        EXPECT_EQ(now[1].b_begin, 201U);
        EXPECT_EQ(now[1].b_end, 202U);
        EXPECT_EQ(places.undecided(text.all()), 2U);
        if (!undone) {
            text.undo(); // in one step
            EXPECT_EQ(text.all(), mine);
        }
    }
}

} // namespace
