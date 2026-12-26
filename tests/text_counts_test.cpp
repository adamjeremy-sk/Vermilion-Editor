// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the counts that follow a document and its selection, with a real main loop.

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <functional>
#include <string>

#include "ui/gtkx/object_ptr.h"
#include "ui/text_counts.h"

namespace {

using vermilion::TextCount;
using vermilion::gtkx::ObjectPtr;
using vermilion::ui::TextCounts;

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
    ObjectPtr<GtkTextBuffer> buffer_ =
        ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
    int changes_ = 0;
    TextCounts counts_{[this] { ++changes_; }};

    void put(const std::string& text) { gtk_text_buffer_set_text(buffer_.get(), text.c_str(), -1); }
    void select(int from, int to) {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_iter_at_offset(buffer_.get(), &start, from);
        gtk_text_buffer_get_iter_at_offset(buffer_.get(), &end, to);
        gtk_text_buffer_select_range(buffer_.get(), &end, &start);
    }
};

TEST_F(TextCountsTest, NothingIsCountedUntilSomebodyLooks) {
    put("one two");
    counts_.follow(buffer_.get());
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
    counts_.follow(buffer_.get());
    ASSERT_TRUE(wait([this] { return counts_.document().has_value(); }));
    EXPECT_FALSE(counts_.selection().has_value());
    select(4, 13);
    ASSERT_TRUE(wait([this] { return counts_.selection().has_value(); }));
    EXPECT_EQ(*counts_.selection(), (TextCount{2, 9, 1}));
    select(0, 0);
    EXPECT_FALSE(counts_.selection().has_value());
    gtk_text_buffer_insert_at_cursor(buffer_.get(), "zero ", -1);
    EXPECT_EQ(counts_.document()->words, 4u); // the last count until the new one is there
    EXPECT_TRUE(wait([this] { return counts_.document()->words == 5u; }));
}

TEST_F(TextCountsTest, ALargeTextIsCountedInSlicesAndAnEditStartsAgain) {
    std::string text;
    for (int i = 0; i < 300000; ++i) {
        text += "two words\n";
    }
    put(text);
    counts_.set_wanted(true);
    counts_.follow(buffer_.get());
    gint64 longest = 0;
    int turns = 0;
    ASSERT_TRUE(wait([&] {
        const gint64 begin = g_get_monotonic_time();
        g_main_context_iteration(nullptr, FALSE);
        longest = std::max(longest, g_get_monotonic_time() - begin);
        if (++turns == 3) {
            gtk_text_buffer_insert_at_cursor(buffer_.get(), " more", -1);
        }
        return counts_.document().has_value();
    }));
    EXPECT_EQ(*counts_.document(), (TextCount{600001, 3000005, 300001}));
    EXPECT_LT(longest, 200000);
}

TEST_F(TextCountsTest, AnotherDocumentBeginsAnew) {
    put("one two");
    counts_.set_wanted(true);
    counts_.follow(buffer_.get());
    ASSERT_TRUE(wait([this] { return counts_.document().has_value(); }));
    counts_.follow(nullptr);
    EXPECT_FALSE(counts_.document().has_value());
    gtk_text_buffer_insert_at_cursor(buffer_.get(), "x ", -1); // nobody follows it now
    EXPECT_FALSE(counts_.document().has_value());
}

// The last tab closes right after the selection has changed.
TEST_F(TextCountsTest, ATextThatGoesIsNotCountedAnyMore) {
    counts_.set_wanted(true);
    put("one two three");
    counts_.follow(buffer_.get());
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
