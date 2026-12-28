// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for a search that gives up on a costly pattern: session, status line, Replace All.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "core/search_messages.h"
#include "core/search_options.h"
#include "flow/debounce_timer.h"
#include "flow/replace_controller.h"
#include "flow/search_controller.h"
#include "flow/search_session.h"
#include "own_text_util.h"

namespace {

using vermilion::DebounceTimer;
using vermilion::FindResult;
using vermilion::OwnText;
using vermilion::ReplaceAllResult;
using vermilion::ReplaceController;
using vermilion::ReplaceScope;
using vermilion::ReplaceStart;
using vermilion::search_gave_up_message;
using vermilion::SearchController;
using vermilion::SearchOptions;
using vermilion::SearchSession;
using vermilion::test::searched_text;
using vermilion::test::Shown;

// Nested repetition: on a run of 30 letters a that ends in "!", PCRE2 passes its match limit
// (about 10 million steps) and the library gives up the search.
const char* const kCostly = "^(a+)+$";

// A line on which kCostly gives up, after a first line it does not match.
std::string costly_text() {
    return "x\n" + std::string(30, 'a') + "!\n";
}

// `lines` lines of "aa", which kCostly matches cheaply, then the line on which it gives up.
std::string cheap_lines_then_costly(int lines) {
    std::string text;
    for (int i = 0; i < lines; ++i) {
        text += "aa\n";
    }
    return text + std::string(30, 'a') + "!\n";
}

// The library searches a stretch of text ahead at once (about a hundred short lines in
// GtkSourceView 5.12) and gives up for all of it, so the cheap matches that a run replaces
// before the stop lie further than that from the costly line.
const int kCheapLines = 200;

// What cheap_lines_then_costly(kCheapLines) becomes when Replace All puts "b" for each "aa".
std::string replaced_then_costly() {
    std::string text;
    for (int i = 0; i < kCheapLines; ++i) {
        text += "b\n";
    }
    return text + std::string(30, 'a') + "!\n";
}

SearchOptions regex_of(const std::string& text) {
    SearchOptions options;
    options.text = text;
    options.regex = true;
    return options;
}

SearchOptions plain(const std::string& text) {
    SearchOptions options;
    options.text = text;
    return options;
}

// Runs the main loop until `done` returns true, for at most five seconds.
void wait_until(const std::function<bool()>& done) {
    const gint64 deadline = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
    while (!done() && g_get_monotonic_time() < deadline) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(1000);
    }
}

// A timer that never fires on its own: the tests apply the typed text themselves.
class StillTimer : public DebounceTimer {
public:
    void start(unsigned, std::function<void()> fire) override { fire_ = std::move(fire); }
    void stop() override { fire_ = nullptr; }

private:
    std::function<void()> fire_;
};

// The scheduler of a Replace All job: fire_now() runs the next slice.
class StepTimer : public DebounceTimer {
public:
    void start(unsigned, std::function<void()> fire) override { fire_ = std::move(fire); }
    void stop() override { fire_ = nullptr; }
    bool fire_now() {
        std::function<void()> fire = std::move(fire_);
        fire_ = nullptr;
        if (!fire) {
            return false;
        }
        fire();
        return true;
    }

private:
    std::function<void()> fire_;
};

class SearchGaveUpTest : public ::testing::Test {
protected:
    OwnText& document() const { return *document_; }

    // Puts `text` into buffer_ with the cursor at the start.
    void put(const std::string& text) {
        document().load(text);
        document().select({0, 0});
    }

    // Selects the whole text.
    void select_all() { document().select({0, document().characters()}); }

    std::string text() const { return document().all(); }

    std::shared_ptr<OwnText> document_ = std::make_shared<OwnText>();
};

TEST_F(SearchGaveUpTest, ACostlyPatternGivesUpAndFindsNothing) {
    put(costly_text());
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(regex_of(kCostly));
    wait_until([&] { return !session.searching(); });
    EXPECT_TRUE(session.gave_up());
    EXPECT_EQ(session.count(), 0);
    const FindResult next = session.find_next();
    EXPECT_FALSE(next.found);
    EXPECT_FALSE(session.find_previous().found);
    EXPECT_TRUE(session.gave_up());
}

TEST_F(SearchGaveUpTest, ACheapPatternOnTheSameTextDoesNotGiveUp) {
    put(costly_text());
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(regex_of("^a+!$"));
    wait_until([&] { return !session.searching(); });
    EXPECT_EQ(session.count(), 1);
    EXPECT_FALSE(session.gave_up());
    EXPECT_TRUE(session.find_next().found);
}

TEST_F(SearchGaveUpTest, ANewPatternEndsTheStop) {
    put(costly_text());
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(regex_of(kCostly));
    wait_until([&] { return session.gave_up(); });
    ASSERT_TRUE(session.gave_up());
    session.set_options(regex_of("a+"));
    wait_until([&] { return !session.searching(); });
    EXPECT_EQ(session.count(), 1);
    EXPECT_FALSE(session.gave_up());
}

TEST_F(SearchGaveUpTest, APlainSearchForTheSameTextNeverGivesUp) {
    put(costly_text() + "^(a+)+$\n");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain(kCostly));
    wait_until([&] { return !session.searching(); });
    EXPECT_EQ(session.count(), 1);
    EXPECT_FALSE(session.gave_up());
}

TEST_F(SearchGaveUpTest, ASearchThatIsNotActiveNeverGivesUp) {
    put(costly_text());
    Shown shown;
    SearchSession session(*document_, shown);
    EXPECT_FALSE(session.gave_up());
    session.set_options(regex_of(kCostly));
    wait_until([&] { return session.gave_up(); });
    ASSERT_TRUE(session.gave_up());
    session.set_options(regex_of(""));
    EXPECT_FALSE(session.gave_up());
    session.set_options(regex_of("(a+"));
    EXPECT_FALSE(session.gave_up());
}

TEST_F(SearchGaveUpTest, FindNextMeetsTheLimitAtOnceAndSaysSo) {
    put(costly_text());
    Shown shown;
    SearchSession session(*document_, shown);
    int calls = 0;
    session.set_on_count_changed([&] { ++calls; });
    session.set_options(regex_of(kCostly));
    calls = 0;
    EXPECT_FALSE(session.find_next().found);
    EXPECT_TRUE(session.gave_up());
    EXPECT_GE(calls, 1);
}

TEST_F(SearchGaveUpTest, AReplaceAllRunSaysItGaveUpAfterWhatItReplaced) {
    put(cheap_lines_then_costly(kCheapLines));
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(regex_of(kCostly));
    ASSERT_TRUE(session.begin_replace_run("b", 0, document().characters()));
    EXPECT_TRUE(session.replace_run_slice(0, 0).finished);
    const ReplaceAllResult result = session.end_replace_run();
    EXPECT_EQ(result.count, 200u);
    EXPECT_TRUE(result.gave_up);
    EXPECT_EQ(text(), replaced_then_costly());
}

TEST_F(SearchGaveUpTest, AnOrdinaryReplaceAllRunDoesNotSayItGaveUp) {
    put("aa\naa\n");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(regex_of(kCostly));
    ASSERT_TRUE(session.begin_replace_run("b", 0, document().characters()));
    EXPECT_TRUE(session.replace_run_slice(0, 0).finished);
    const ReplaceAllResult result = session.end_replace_run();
    EXPECT_EQ(result.count, 2u);
    EXPECT_FALSE(result.gave_up);
}

TEST_F(SearchGaveUpTest, TheStatusLineSaysTheSearchStopped) {
    put(costly_text());
    SearchController controller(std::make_unique<StillTimer>());
    controller.search_in(searched_text(document_));
    controller.set_regex(true);
    controller.set_text(kCostly);
    controller.apply();
    wait_until([&] { return controller.status() == search_gave_up_message(); });
    EXPECT_EQ(controller.status(), search_gave_up_message());
    EXPECT_TRUE(controller.status_is_problem());
    controller.set_text("a+");
    controller.apply();
    wait_until([&] { return controller.status() == "1 match"; });
    EXPECT_EQ(controller.status(), "1 match");
    EXPECT_FALSE(controller.status_is_problem());
}

TEST_F(SearchGaveUpTest, FindNextShowsTheStopAtOnce) {
    put(costly_text());
    SearchController controller(std::make_unique<StillTimer>());
    controller.search_in(searched_text(document_));
    controller.set_regex(true);
    controller.set_text(kCostly);
    EXPECT_FALSE(controller.find_next().found);
    EXPECT_EQ(controller.status(), search_gave_up_message());
    EXPECT_TRUE(controller.status_is_problem());
}

TEST_F(SearchGaveUpTest, ReplaceAllSaysHowFarItGotBeforeTheStop) {
    put(cheap_lines_then_costly(kCheapLines));
    SearchController search(std::make_unique<StillTimer>());
    std::unique_ptr<StepTimer> owned = std::make_unique<StepTimer>();
    StepTimer* timer = owned.get();
    ReplaceController replace(search, std::move(owned));
    search.search_in(searched_text(document_));
    search.set_regex(true);
    search.set_text(kCostly);
    replace.set_replacement("b");
    ASSERT_EQ(replace.start_replace_all(), ReplaceStart::Started);
    for (int fired = 0; fired < 100 && timer->fire_now(); ++fired) {
    }
    EXPECT_FALSE(replace.job_active());
    EXPECT_EQ(search.status(),
              "Stopped after replacing 200 matches: the pattern is too costly here");
    EXPECT_EQ(text(), replaced_then_costly());
}

TEST_F(SearchGaveUpTest, ReplaceAllInASelectionSaysSoBeforeTheStop) {
    put(cheap_lines_then_costly(kCheapLines));
    SearchController search(std::make_unique<StillTimer>());
    std::unique_ptr<StepTimer> owned = std::make_unique<StepTimer>();
    StepTimer* timer = owned.get();
    ReplaceController replace(search, std::move(owned));
    search.search_in(searched_text(document_));
    select_all();
    replace.capture_selection();
    ASSERT_TRUE(replace.choose_scope(ReplaceScope::SelectionOnly));
    search.set_regex(true);
    search.set_text(kCostly);
    replace.set_replacement("b");
    ASSERT_EQ(replace.start_replace_all(), ReplaceStart::Started);
    for (int fired = 0; fired < 100 && timer->fire_now(); ++fired) {
    }
    EXPECT_FALSE(replace.job_active());
    EXPECT_EQ(search.status(), "Stopped after replacing 200 matches in the selection: the pattern "
                               "is too costly here");
    EXPECT_EQ(text(), replaced_then_costly());
}

TEST_F(SearchGaveUpTest, ReplaceAllOnAStoppedSearchReplacesNothingAndSaysWhy) {
    put(costly_text());
    SearchController search(std::make_unique<StillTimer>());
    std::unique_ptr<StepTimer> owned = std::make_unique<StepTimer>();
    StepTimer* timer = owned.get();
    ReplaceController replace(search, std::move(owned));
    search.search_in(searched_text(document_));
    search.set_regex(true);
    search.set_text(kCostly);
    search.apply();
    wait_until([&] { return search.status() == search_gave_up_message(); });
    replace.set_replacement("b");
    ASSERT_EQ(replace.start_replace_all(), ReplaceStart::Started);
    for (int fired = 0; fired < 100 && timer->fire_now(); ++fired) {
    }
    EXPECT_FALSE(replace.job_active());
    EXPECT_EQ(search.status(), "Stopped, nothing was replaced: the pattern is too costly here");
    EXPECT_EQ(text(), costly_text());
}

} // namespace
