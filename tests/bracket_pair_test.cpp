// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the bracket at the cursor and the one that belongs to it.

#include "flow/bracket_pair.h"

#include <gtest/gtest.h>

#include <random>
#include <string>

#include "text/own_text.h"

namespace {

using vermilion::kBracketReach;
using vermilion::OwnText;

// The places of the two, "3 9", for the cursor at the "|"; empty for none. In `kinds` a "c" stands
// for each character that is in a comment and an "s" for one in a string.
std::string pair_at(std::string marked, const std::string& kinds = "") {
    const std::size_t at = marked.find('|');
    marked.erase(at, 1);
    OwnText text;
    text.load(marked);
    const auto pair = vermilion::bracket_pair(text, static_cast<int>(at), [&kinds](int place) {
        const auto index = static_cast<std::size_t>(place);
        return index >= kinds.size() ? 0 : kinds[index] == 'c' ? 1 : kinds[index] == 's' ? 2 : 0;
    });
    return pair ? std::to_string(pair->bracket) + " " + std::to_string(pair->other) : "";
}

TEST(BracketPairTest, TheOneBehindTheCursorCountsBeforeTheOneBeforeIt) {
    EXPECT_EQ(pair_at("|(a)"), "0 2");
    EXPECT_EQ(pair_at("(|a)"), "0 2");
    EXPECT_EQ(pair_at("(a)|"), "2 0");
    EXPECT_EQ(pair_at("(a)|[b]"), "3 5");
    EXPECT_EQ(pair_at("(a|a)"), "");
    EXPECT_EQ(pair_at("(a\n|b)"), "");
    EXPECT_EQ(pair_at("|"), "");
}

TEST(BracketPairTest, PairsInsideAreLeftOut) {
    EXPECT_EQ(pair_at("|{ {} [}] }"), "0 6");
    EXPECT_EQ(pair_at("|(()\n())"), "0 6");
    EXPECT_EQ(pair_at("|(()"), "");
    EXPECT_EQ(pair_at("|<\xc3\xa9\xe6\x97\xa5<>>"), "0 5"); // letters of several bytes
}

TEST(BracketPairTest, ACommentAndAStringKeepTheirOwn) {
    EXPECT_EQ(pair_at("|( /* ) */ )", "  ccccccc  "), "0 10");
    EXPECT_EQ(pair_at("( /* |( */ )", "  ccccccc  "), "");
    EXPECT_EQ(pair_at("f|(\")\")", "  sss "), "1 5");
}

TEST(BracketPairTest, TheSearchHasItsLimit) {
    const std::string near(static_cast<std::size_t>(kBracketReach) - 1, ' ');
    EXPECT_NE(pair_at("|(" + near + ")"), "");
    EXPECT_EQ(pair_at("|(" + near + " )"), "");
    EXPECT_NE(pair_at("(" + near + ")|"), "");
    EXPECT_EQ(pair_at("( " + near + ")|"), "");
}

TEST(BracketPairTest, EachIsTheOthersOther) {
    std::mt19937 random(7);
    const std::string signs = "()[]{}a\n";
    int found = 0;
    for (int round = 0; round < 2000; ++round) {
        std::string some;
        for (int i = 0; i < 30; ++i) {
            some += signs[random() % signs.size()];
        }
        OwnText text;
        text.load(some);
        const auto none = [](int) { return 0; };
        for (int at = 0; at < 30; ++at) {
            const auto pair = vermilion::bracket_pair(text, at, none);
            if (pair && pair->bracket == at) {
                const auto back = vermilion::bracket_pair(text, pair->other, none);
                ASSERT_TRUE(back.has_value());
                EXPECT_EQ(back->other, at) << some;
                ++found;
            }
        }
    }
    EXPECT_GT(found, 1000);
}

} // namespace
