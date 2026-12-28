// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests that the places of a merge stay with their lines while the text is edited.

#include "flow/merge_places.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "plain_text.h"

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
        {0, 0, "zero\n", 2, 4},  // a line before it
        {4, 4, "new\n", 1, 4},   // one typed at its start is in it
        {14, 14, "new\n", 1, 3}, // one typed right below is not
        {8, 8, "new\n", 1, 4},   {8, 14, "", 1, 2},
        {0, 4, "", 0, 2},        {3, 4, "", 0, 2}, // its first line joins the one before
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

} // namespace
