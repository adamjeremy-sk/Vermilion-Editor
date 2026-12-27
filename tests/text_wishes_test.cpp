// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests who gets the text of a clipboard when an earlier reader never got an answer.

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
            told_.push_back(who + ": " + (got.silent ? "silent" : got.text.value_or("nothing")));
        };
    }
    void answer(const std::string& text) {
        if (const TextWishes::Done done = wishes_.take()) {
            done(ClipboardText{text, false});
        }
    }
    static void wait(int ms) {
        const gint64 end = g_get_monotonic_time() + static_cast<gint64>(ms) * 1000;
        while (g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(500);
        }
    }

    TextWishes wishes_{60};
    std::vector<std::string> told_;
};

TEST_F(TextWishesTest, TwoQuickPastesBothGetTheirText) {
    wishes_.ask(as("a"));
    wishes_.ask(as("b"));
    answer("one");
    answer("two");
    EXPECT_EQ(told_, (std::vector<std::string>{"a: one", "b: two"}));
    EXPECT_TRUE(wishes_.empty());
}

// The owner froze while A waited. The answer to B's question comes to whoever asked first.
TEST_F(TextWishesTest, AfterASilentOwnerTheNextTextIsForTheNextReader) {
    wishes_.ask(as("a"));
    wait(120);
    EXPECT_EQ(told_, std::vector<std::string>{"a: silent"});
    wishes_.ask(as("b"));
    answer("four");
    answer("late"); // nobody waits any more
    wait(120);
    EXPECT_EQ(told_, (std::vector<std::string>{"a: silent", "b: four"}));
}

TEST_F(TextWishesTest, AnotherOwnerEndsTheWaitAtOnce) {
    wishes_.ask(as("a"));
    wishes_.owner_changed();
    wishes_.ask(as("b"));
    answer("four");
    EXPECT_EQ(told_, (std::vector<std::string>{"a: nothing", "b: four"}));
}

TEST_F(TextWishesTest, WhoeverIsToldMayAskAgain) {
    wishes_.ask([this](const ClipboardText&) { wishes_.ask(as("again")); });
    wishes_.owner_changed();
    EXPECT_FALSE(wishes_.empty());
    wait(120);
    EXPECT_EQ(told_, std::vector<std::string>{"again: silent"});
}

} // namespace
