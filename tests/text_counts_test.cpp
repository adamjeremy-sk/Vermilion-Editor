// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the counts that follow a document and its selection, with a real main loop.

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <functional>
#include <string>

#include "flow/text_counts.h"
#include "own_text_util.h"

namespace {

using vermilion::OwnText;
using vermilion::TextCount;
using vermilion::TextCounts;
using vermilion::test::set_all;
using vermilion::test::type_in;

bool wait(const std::function<bool()>& done) {
    const gint64 end = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
    while (!done() && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(500);
    }
    return done();
}

class TextCountsTest : public ::testing::Test {
protected:
    std::shared_ptr<OwnText> document_ = std::make_shared<OwnText>();
    int changes_ = 0;
    TextCounts counts_{[this] { ++changes_; }};

    void put(const std::string& text) {
        document_->load(text);
        select(document_->characters(), document_->characters());
    }
    void select(int from, int to) {
        const int start = from;
        const int end = to;
        document_->select({start, end});
    }
};

TEST_F(TextCountsTest, NothingIsCountedUntilSomebodyLooks) {
    put("one two");
    counts_.follow(document_);
    for (int i = 0; i < 100; ++i) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(500);
    }
    EXPECT_FALSE(counts_.document().has_value());
    counts_.set_wanted(true);
    ASSERT_TRUE(wait([this] { return counts_.document().has_value(); }));
    EXPECT_EQ(*counts_.document(), (TextCount{2, 7, 1}));
}

TEST_F(TextCountsTest, TheCountFollowsTheTextAndTheSelection) {
    put("one two three\nfour");
    counts_.set_wanted(true);
    counts_.follow(document_);
    ASSERT_TRUE(wait([this] { return counts_.document().has_value(); }));
    EXPECT_FALSE(counts_.selection().has_value());
    select(4, 13);
    ASSERT_TRUE(wait([this] { return counts_.selection().has_value(); }));
    EXPECT_EQ(*counts_.selection(), (TextCount{2, 9, 1}));
    select(0, 0);
    EXPECT_FALSE(counts_.selection().has_value());
    document_->replace(0, 0, "zero ");
    EXPECT_EQ(counts_.document()->words, 4u); // the last count until the new one is there
    EXPECT_TRUE(wait([this] { return counts_.document()->words == 5u; }));
}

TEST_F(TextCountsTest, ALargeTextDoesNotStopTheWindowAndAnEditStartsAgain) {
    std::string text;
    for (int i = 0; i < 300000; ++i) {
        text += "two words\n";
    }
    put(text);
    counts_.set_wanted(true);
    counts_.follow(document_);
    gint64 longest = 0;
    int turns = 0;
    ASSERT_TRUE(wait([&] {
        const gint64 begin = g_get_monotonic_time();
        g_main_context_iteration(nullptr, FALSE);
        longest = std::max(longest, g_get_monotonic_time() - begin);
        if (++turns == 3) {
            type_in(*document_, " more");
        }
        return counts_.document().has_value();
    }));
    EXPECT_EQ(*counts_.document(), (TextCount{600001, 3000005, 300001}));
    EXPECT_LT(longest, 200000);
}

TEST_F(TextCountsTest, AnotherDocumentBeginsAnew) {
    put("one two");
    counts_.set_wanted(true);
    counts_.follow(document_);
    ASSERT_TRUE(wait([this] { return counts_.document().has_value(); }));
    counts_.follow(nullptr);
    EXPECT_FALSE(counts_.document().has_value());
    type_in(*document_, "x "); // nobody follows it now
    EXPECT_FALSE(counts_.document().has_value());
}

// The last tab closes right after the selection has changed.
TEST_F(TextCountsTest, ATextThatGoesIsNotCountedAnyMore) {
    counts_.set_wanted(true);
    put("one two three");
    counts_.follow(document_);
    select(0, 7);
    counts_.follow(nullptr);
    for (int i = 0; i < 400; ++i) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(1000);
    }
    EXPECT_FALSE(counts_.document().has_value());
    EXPECT_FALSE(counts_.selection().has_value());
}

} // namespace
