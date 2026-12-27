// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests who gets the text of a clipboard when an earlier owner answers late, or never.

#include "flow/text_wishes.h"

#include <glib.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

using vermilion::ClipboardText;
using vermilion::TextWishes;

class TextWishesTest : public ::testing::Test {
protected:
    TextWishes::Done as(const std::string& who) {
        return [this, who](const ClipboardText& got) {
            told_.push_back(who + ": " +
                            (got.text                                        ? *got.text
                             : got.miss == vermilion::ClipboardMiss::Silent  ? "silent"
                             : got.miss == vermilion::ClipboardMiss::Changed ? "changed"
                                                                             : "nothing"));
        };
    }
    void answer(const std::string& text) {
        wishes_.answered(wishes_.owner(), ClipboardText{text});
    }
    static void wait(int ms) {
        const gint64 end = g_get_monotonic_time() + static_cast<gint64>(ms) * 1000;
        while (g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
    }

    using Told = std::vector<std::string>;
    int readings_ = 0;
    TextWishes wishes_{[this] { ++readings_; }, false, 60};
    Told told_;
};

TEST_F(TextWishesTest, TwoQuickPastesBothGetTheirText) {
    wishes_.ask(as("a"));
    wishes_.ask(as("b"));
    answer("one");
    answer("two");
    EXPECT_EQ(told_, (Told{"a: one", "b: two"}));
    EXPECT_TRUE(wishes_.empty());
    EXPECT_EQ(readings_, 2) << "as a rule each paste reads once";
}

TEST_F(TextWishesTest, ASilentOwnerIsToldOfAfterAWhile) {
    wishes_.ask(as("a"));
    wait(40);
    wishes_.heard(); // a piece of a large text
    wait(40);
    EXPECT_TRUE(told_.empty());
    wait(60);
    EXPECT_EQ(told_, Told{"a: silent"});
}

// The owner froze while A waited, and never answers. The next one's first answer goes to A's
// reader; it counts once it has come twice.
TEST_F(TextWishesTest, AfterAnOwnerThatNeverAnswersTheNextTextIsReadTwice) {
    wishes_.ask(as("a"));
    wishes_.owner_changed();
    wishes_.ask(as("b"));
    answer("four");
    EXPECT_EQ(told_, Told{"a: changed"});
    EXPECT_EQ(readings_, 3);
    answer("four");
    EXPECT_EQ(told_, (Told{"a: changed", "b: four"}));
    wishes_.ask(as("c"));
    answer("four");
    EXPECT_EQ(told_.back(), "c: four") << "known by now";
    EXPECT_EQ(readings_, 4);
}

// The old owner wakes up after the clipboard has changed hands: what it says is not pasted.
TEST_F(TextWishesTest, ALateAnswerOfAnEarlierOwnerIsNotTaken) {
    wishes_.ask(as("a"));
    wishes_.ask(as("b"));
    wishes_.owner_changed();
    wishes_.ask(as("c"));
    answer("old");
    answer("old");
    EXPECT_EQ(told_.size(), 2U);
    answer("new");
    answer("new");
    answer("new");
    EXPECT_EQ(told_.back(), "c: new");
    wishes_.ask(as("d"));
    answer("new");
    EXPECT_EQ(told_.back(), "d: new");
}

TEST_F(TextWishesTest, AnOwnerThatEndsIsNoOtherText) {
    wishes_.ask(as("a"));
    wishes_.owner_changed(true);
    EXPECT_EQ(told_, Told{"a: nothing"});
}

// A long text of the old owner was on its way already when the clipboard changed hands.
TEST_F(TextWishesTest, AnAnswerThatBeganBeforeIsTheOldOwners) {
    wishes_.ask(as("a"));
    const unsigned before = wishes_.owner();
    wishes_.owner_changed();
    wishes_.ask(as("b"));
    wishes_.answered(before, ClipboardText{"old"});
    EXPECT_EQ(told_, Told{"a: changed"});
    answer("new");
    EXPECT_EQ(told_, (Told{"a: changed", "b: new"})) << "no old answer is left";
}

TEST_F(TextWishesTest, WhereEachReaderGetsItsOwnAnswerNothingIsReadTwice) {
    int readings = 0;
    TextWishes exact([&readings] { ++readings; }, true, 60);
    exact.ask(as("a"));
    const unsigned before = exact.owner();
    exact.owner_changed();
    exact.ask(as("b"));
    exact.answered(before, ClipboardText{"old"});
    exact.answered(exact.owner(), ClipboardText{"new"});
    EXPECT_EQ(told_, (Told{"a: changed", "b: new"}));
    EXPECT_EQ(readings, 2);
}

TEST_F(TextWishesTest, WhoeverIsToldMayAskAgain) {
    wishes_.ask([this](const ClipboardText&) { wishes_.ask(as("again")); });
    wishes_.owner_changed();
    EXPECT_FALSE(wishes_.empty());
    wait(120);
    EXPECT_EQ(told_, Told{"again: silent"});
}

} // namespace
