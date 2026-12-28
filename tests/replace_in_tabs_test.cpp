// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of Replace All in several documents, on texts that need no toolkit.

#include "flow/replace_in_tabs.h"

#include <glib.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "flow/glib_timer.h"
#include "plain_text.h"

namespace {

using vermilion::DocumentId;
using vermilion::ReplaceInTabs;
using vermilion::SearchOptions;
using Ids = std::vector<DocumentId>;

class ReplaceInTabsTest : public ::testing::Test {
protected:
    // An open document; its id is its number, from 1.
    PlainText& open(const std::string& name, const std::string& text, bool editable = true) {
        texts_.push_back(std::make_shared<PlainText>(text));
        tabs_.push_back({texts_.size(), name, "", texts_.back(), editable});
        return *texts_.back();
    }

    void start(const std::string& text, const std::string& with, bool regex = false) {
        ReplaceInTabs::Host host;
        host.tabs = [this] { return tabs_; };
        host.choose = [this](const std::vector<ReplaceInTabs::Counted>& found) { asked_ = found; };
        host.lock = [this](DocumentId id) {
            return refused_.count(id) == 0 && locked_.insert(id).second;
        };
        host.unlock = [this](DocumentId id) { EXPECT_EQ(locked_.erase(id), 1u); };
        host.progress = [this] {
            if (on_progress_) {
                on_progress_();
            }
        };
        host.done = [this](const std::string& message) {
            EXPECT_FALSE(work_->active());
            said_.push_back(message);
        };
        work_ = std::make_unique<ReplaceInTabs>(std::move(host),
                                                std::make_unique<vermilion::GlibTimer>());
        SearchOptions options;
        options.text = text;
        options.regex = regex;
        work_->start(options, with);
    }

    bool until(const std::function<bool()>& done) {
        const gint64 end = g_get_monotonic_time() + 20 * G_USEC_PER_SEC;
        while (!done() && g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
        }
        return done();
    }
    bool until_asked() {
        return until([this] { return !asked_.empty(); });
    }
    std::string outcome() {
        until([this] { return !said_.empty(); });
        EXPECT_EQ(said_.size(), 1u);
        EXPECT_TRUE(locked_.empty());
        for (const auto& text : texts_) {
            EXPECT_FALSE(text->step_open());
            EXPECT_EQ(text->hushes, 0);
        }
        return said_.empty() ? "" : said_.front();
    }

    std::vector<std::shared_ptr<PlainText>> texts_;
    std::vector<ReplaceInTabs::Tab> tabs_;
    std::vector<ReplaceInTabs::Counted> asked_;
    std::set<DocumentId> locked_;
    std::set<DocumentId> refused_;
    std::vector<std::string> said_;
    std::function<void()> on_progress_;
    std::unique_ptr<ReplaceInTabs> work_;
};

TEST_F(ReplaceInTabsTest, TheOnesThatAreTickedAreChangedWithOneStepOfUndoEach) {
    PlainText& a = open("a.txt", "one two one");
    open("none.txt", "two");
    PlainText& c = open("c.txt", "one\n");
    PlainText& d = open("d.txt", "one one one");
    a.select({4, 4});
    start("one", "three");
    ASSERT_TRUE(until_asked());
    ASSERT_EQ(asked_.size(), 3u);
    EXPECT_EQ(asked_[0].tab.name, "a.txt");
    EXPECT_EQ(asked_[0].matches, 2u);
    EXPECT_EQ(asked_[1].matches, 1u);
    EXPECT_EQ(asked_[2].matches, 3u);
    EXPECT_TRUE(work_->active());
    work_->replace(Ids{1, 4});
    EXPECT_EQ(locked_, (std::set<DocumentId>{1, 4}));
    EXPECT_EQ(outcome(), "Replaced 5 matches: a.txt, d.txt");
    EXPECT_EQ(a.all(), "three two three");
    EXPECT_EQ(c.all(), "one\n");
    EXPECT_EQ(d.all(), "three three three");
    EXPECT_EQ(a.steps, 1);
    EXPECT_EQ(c.steps, 0);
    EXPECT_EQ(d.steps, 1);
    EXPECT_EQ(a.selection().cursor, 6); // before "two" still
}

TEST_F(ReplaceInTabsTest, NothingIsAskedWhenOneTabHasThemAll) {
    open("a.txt", "two");
    PlainText& b = open("b.txt", "one\none\n");
    start("^", "> ", true);
    ASSERT_TRUE(until_asked()); // each line of both
    work_->cancel();
    EXPECT_EQ(outcome(), "Stopped, nothing was replaced");
    said_.clear();
    asked_.clear();
    start("one", "1");
    EXPECT_EQ(outcome(), "Replaced 2 matches: b.txt");
    EXPECT_TRUE(asked_.empty());
    EXPECT_EQ(b.all(), "1\n1\n");
}

TEST_F(ReplaceInTabsTest, NoMatchesAnywhere) {
    open("a.txt", "two");
    open("empty.txt", "");
    start("one", "1");
    EXPECT_EQ(outcome(), "Nothing to replace");
}

TEST_F(ReplaceInTabsTest, WhatCannotBeEditedIsLeftOutAndNamed) {
    PlainText& locked = open("read-only.txt", "one", false);
    open("without.txt", "two", false); // not worth a word
    open("a.txt", "one");
    open("b.txt", "one");
    refused_.insert(4); // began to be saved while the question was open
    start("one", "1");
    ASSERT_TRUE(until_asked());
    EXPECT_EQ(asked_.size(), 2u);
    work_->replace(Ids{3, 4});
    EXPECT_EQ(outcome(), "Replaced 1 match: a.txt. Left out, because it cannot be edited now: "
                         "read-only.txt, b.txt");
    EXPECT_EQ(locked.all(), "one");
}

// What is not whole yet is named even when it has no match so far.
TEST_F(ReplaceInTabsTest, ADocumentThatIsStillLoadedIsNamed) {
    open("a.txt", "one");
    open("loading.txt", "", false);
    tabs_.back().loading = true;
    start("one", "1");
    EXPECT_EQ(outcome(), "Replaced 1 match: a.txt. Left out, because it cannot be edited now: "
                         "loading.txt");
}

TEST_F(ReplaceInTabsTest, APatternThatIsTooCostlyIsNoPatternWithoutAMatch) {
    open("costly.txt", std::string(200000, 'a') + "!");
    start("(a|aa)+$", "1", true);
    EXPECT_EQ(outcome(), "Nothing to replace. The pattern is too costly for all of: costly.txt");
    said_.clear();
    open("b.txt", "b");
    start("(a|aa)+$|b$", "1", true);
    EXPECT_EQ(outcome(),
              "Replaced 1 match: b.txt. The pattern is too costly for all of: costly.txt");
}

TEST_F(ReplaceInTabsTest, ManyNamesAreNotAllNamed) {
    Ids all;
    for (int i = 1; i <= 80; ++i) {
        open("file" + std::to_string(i) + ".txt", "one");
        all.push_back(static_cast<DocumentId>(i));
    }
    start("one", "1");
    ASSERT_TRUE(until_asked());
    work_->replace(all);
    const std::string said = outcome();
    EXPECT_EQ(said.rfind("Replaced 80 matches: file1.txt, file2.txt, ", 0), 0u) << said;
    EXPECT_NE(said.find(" more"), std::string::npos) << said;
    EXPECT_LT(said.size(), 220u);
}

// As many matches are counted as are replaced, also those without a character.
TEST_F(ReplaceInTabsTest, PlacesWithoutACharacterAreCountedAsTheyAreReplaced) {
    PlainText& a = open("a.txt", "x\ny\n");
    PlainText& b = open("b.txt", "x\ny");
    start("^", "> ", true);
    ASSERT_TRUE(until_asked());
    EXPECT_EQ(asked_[0].matches, 2u);
    EXPECT_EQ(asked_[1].matches, 2u);
    work_->replace(Ids{1, 2});
    EXPECT_EQ(outcome(), "Replaced 4 matches: a.txt, b.txt");
    EXPECT_EQ(a.all(), "> x\n> y\n");
    EXPECT_EQ(b.all(), "> x\n> y");
}

TEST_F(ReplaceInTabsTest, ACancelKeepsWhatWasDoneAndSaysWhere) {
    std::string many;
    for (int i = 0; i < 60000; ++i) {
        many += "one ";
    }
    PlainText& a = open("a.txt", "one");
    PlainText& b = open("b.txt", many);
    PlainText& c = open("c.txt", "one");
    start("one", "three");
    ASSERT_TRUE(until_asked());
    on_progress_ = [this] {
        EXPECT_EQ(work_->status().rfind("Replacing: ", 0), 0u);
        work_->cancel();
    };
    work_->replace(Ids{1, 2, 3});
    const std::string said = outcome();
    EXPECT_EQ(said.rfind("Stopped after replacing ", 0), 0u) << said;
    EXPECT_NE(said.find("matches: a.txt, b.txt"), std::string::npos) << said;
    EXPECT_EQ(a.all(), "three");
    EXPECT_EQ(b.all().rfind("three ", 0), 0u);
    EXPECT_EQ(c.all(), "one");
    EXPECT_EQ(b.steps, 1);
}

TEST_F(ReplaceInTabsTest, NobodyIsToldWhenItGoesInTheMiddle) {
    open("a.txt", "one");
    PlainText& b = open("b.txt", "one");
    start("one", "1");
    ASSERT_TRUE(until_asked());
    work_->replace(Ids{1, 2});
    work_.reset();
    EXPECT_TRUE(said_.empty());
    EXPECT_FALSE(b.step_open());
    EXPECT_FALSE(texts_[0]->step_open());
}

} // namespace
