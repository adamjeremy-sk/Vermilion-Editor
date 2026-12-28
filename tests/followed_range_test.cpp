// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests that a range stays around its characters, whatever is changed.

#include "text/followed_range.h"

#include <gtest/gtest.h>

#include <string>

#include "plain_text.h"

namespace {

using vermilion::FollowedRange;

struct Change {
    int from;
    int to;
    const char* with;
    const char* inside; // what the range holds afterwards
};

TEST(FollowedRangeTest, HoldsTheSameCharacters) {
    const Change changes[] = {
        {0, 0, "ab", "two"},   {0, 4, "", "two"}, {8, 13, "", "two"},     {4, 4, "ab", "abtwo"},
        {7, 7, "ab", "twoab"}, {5, 6, "", "to"},  {5, 6, "xyz", "txyzo"}, {4, 7, "2", "2"},
        {2, 5, "", "wo"},      {6, 9, "", "tw"},  {4, 7, "", ""},         {0, 13, "all", "all"},
    };
    for (const Change& change : changes) {
        PlainText text("one two three");
        FollowedRange range(text, 4, 7);
        text.replace(change.from, change.to, change.with);
        EXPECT_EQ(text.all().substr(static_cast<std::size_t>(range.from()),
                                    static_cast<std::size_t>(range.to() - range.from())),
                  change.inside)
            << change.from << " to " << change.to << ": " << change.with;
        EXPECT_FALSE(range.gone());
    }
}

TEST(FollowedRangeTest, IsGoneWithTheWholeText) {
    for (const bool kept : {false, true}) {
        PlainText text("one two three");
        FollowedRange range(text, 4, 7);
        range.set_kept(kept);
        text.replace(0, 13, "");
        text.replace(0, 0, "another text");
        EXPECT_EQ(range.gone(), !kept);
    }
}

} // namespace
