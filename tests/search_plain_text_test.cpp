// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests that Find, Replace and Replace All need no text of GTK's.

#include <glib.h>
#include <gtest/gtest.h>

#include <vector>

#include "flow/search_session.h"
#include "plain_text.h"

namespace {

using vermilion::SearchOptions;
using vermilion::SearchSession;
using vermilion::TextMatch;
using vermilion::TextSelection;

struct View : vermilion::SearchView {
    void show_matches(const std::vector<TextMatch>* matches) override { shown = matches; }
    std::vector<TextMatch> hidden() const override { return folded; }

    const std::vector<TextMatch>* shown = nullptr;
    std::vector<TextMatch> folded;
};

SearchOptions options(const char* text, bool regex = false) {
    SearchOptions options;
    options.text = text;
    options.regex = regex;
    return options;
}

void settle(const SearchSession& session) {
    const gint64 end = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
    while (session.searching() && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
    }
}

TEST(SearchPlainTextTest, FindGoesRoundAndBack) {
    PlainText text("one two one\n");
    View view;
    SearchSession session(text, view);
    session.set_options(options("one"));
    settle(session);
    EXPECT_EQ(session.count(), 2);
    ASSERT_NE(view.shown, nullptr);
    EXPECT_EQ(view.shown->size(), 2U);
    EXPECT_TRUE(session.find_next().found);
    EXPECT_EQ(text.selection(), (TextSelection{0, 3}));
    EXPECT_TRUE(session.find_next().found);
    EXPECT_EQ(text.selection(), (TextSelection{8, 11}));
    EXPECT_EQ(session.position(), 2);
    EXPECT_TRUE(session.find_next().wrapped);
    EXPECT_TRUE(session.find_previous().wrapped);
    EXPECT_EQ(text.selection(), (TextSelection{11, 8})); // the cursor at the start
}

TEST(SearchPlainTextTest, NothingIsFoundWhereTheTextIsFolded) {
    PlainText text("one\none\none\n");
    View view;
    view.folded = {TextMatch{4, 8}};
    SearchSession session(text, view);
    session.set_options(options("one"));
    settle(session);
    EXPECT_EQ(session.count(), 2);
}

TEST(SearchPlainTextTest, ReplaceIsOneStepAndSelectsTheNextMatch) {
    PlainText text("one two one\n");
    View view;
    SearchSession session(text, view);
    session.set_options(options("one"));
    settle(session);
    session.find_next();
    const vermilion::ReplaceResult result = session.replace("three");
    EXPECT_TRUE(result.replaced);
    EXPECT_TRUE(result.next.found);
    EXPECT_EQ(text.all(), "three two one\n");
    EXPECT_EQ(text.selection(), (TextSelection{10, 13}));
    EXPECT_EQ(text.steps, 1);
    EXPECT_FALSE(text.step_open());
    EXPECT_EQ(text.hushes, 0);
}

TEST(SearchPlainTextTest, ReplaceAllInSlicesIsOneStep) {
    PlainText text("    a\n        b\n");
    View view;
    SearchSession session(text, view);
    session.set_options(options("^    ", true));
    ASSERT_TRUE(session.begin_replace_run("", 0, text.characters()));
    EXPECT_FALSE(session.replace_run_slice(1, 0).finished);
    EXPECT_TRUE(text.step_open());
    EXPECT_TRUE(session.replace_run_slice(0, 0).finished);
    EXPECT_EQ(session.end_replace_run().count, 2U);
    EXPECT_EQ(text.all(), "a\n    b\n");
    EXPECT_EQ(text.steps, 1);
    EXPECT_FALSE(text.step_open());
}

TEST(SearchPlainTextTest, AnEditOfSomebodyElseEndsTheRun) {
    PlainText text("one one one\n");
    View view;
    SearchSession session(text, view);
    session.set_options(options("one"));
    ASSERT_TRUE(session.begin_replace_run("1", 0, text.characters()));
    session.replace_run_slice(1, 0);
    text.replace(0, 0, "x");
    EXPECT_TRUE(session.replace_run_slice(0, 0).finished);
    EXPECT_TRUE(session.end_replace_run().disturbed);
    EXPECT_EQ(text.all(), "x1 one one\n");
}

TEST(SearchPlainTextTest, ASessionThatGoesLeavesNothingBehind) {
    PlainText text("one\n");
    View view;
    {
        SearchSession session(text, view);
        session.set_options(options("one"));
        ASSERT_TRUE(session.begin_replace_run("1", 0, text.characters()));
    }
    EXPECT_EQ(view.shown, nullptr);
    EXPECT_FALSE(text.step_open());
    text.replace(0, 0, "x"); // nobody listens any more
}

} // namespace
