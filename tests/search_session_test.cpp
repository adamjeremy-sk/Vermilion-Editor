// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the search session: counts, Find Next and Previous, on a real buffer with no display.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <string>

#include "core/search_options.h"
#include "flow/search_session.h"
#include "own_text_util.h"

namespace {

using vermilion::FindResult;
using vermilion::OwnText;
using vermilion::SearchOptions;
using vermilion::SearchSession;
using vermilion::test::set_all;
using vermilion::test::Shown;
using vermilion::test::type_in;

SearchOptions plain(const std::string& text, bool match_case = false, bool whole_word = false) {
    SearchOptions options;
    options.text = text;
    options.match_case = match_case;
    options.whole_word = whole_word;
    return options;
}

SearchOptions regex_of(const std::string& text, bool whole_word = false) {
    SearchOptions options;
    options.text = text;
    options.regex = true;
    options.whole_word = whole_word;
    return options;
}

// Runs the main loop until the session counts `expected` matches, for at most five seconds.
void wait_for_count(const SearchSession& session, int expected) {
    const gint64 deadline = g_get_monotonic_time() + 5 * G_USEC_PER_SEC;
    while (session.count() != expected && g_get_monotonic_time() < deadline) {
        g_main_context_iteration(nullptr, FALSE);
        g_usleep(1000);
    }
}

class SearchSessionTest : public ::testing::Test {
protected:
    OwnText& document() const { return *document_; }

    // Replaces the text and puts the cursor at the start, with nothing selected.
    void set_text(const char* text) {
        set_all(document(), text);
        select(0, 0);
    }

    // Selects the characters from offset `from` to offset `to` (the cursor ends at `to`).
    void select(int from, int to) { document().select({from, to}); }

    int selection_start() const { return document().selection().start(); }

    int selection_end() const { return document().selection().end(); }

    int cursor() const { return document().selection().cursor; }

    std::shared_ptr<OwnText> document_ = std::make_shared<OwnText>();
};

TEST_F(SearchSessionTest, ASessionWithoutOptionsHasNothingToFind) {
    set_text("ab ab ab");
    Shown shown;
    SearchSession session(*document_, shown);
    EXPECT_FALSE(session.active());
    EXPECT_FALSE(session.searching());
    EXPECT_FALSE(session.error().has_value());
    EXPECT_EQ(session.count(), 0);
    EXPECT_EQ(session.position(), 0);
    EXPECT_FALSE(session.find_next().found);
    EXPECT_FALSE(session.find_previous().found);
}

TEST_F(SearchSessionTest, TheScanCountsTheMatchesInTheBuffer) {
    set_text("ab ab ab");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("ab"));
    EXPECT_TRUE(session.active());
    EXPECT_TRUE(session.searching());
    wait_for_count(session, 3);
    EXPECT_EQ(session.count(), 3);
    EXPECT_FALSE(session.searching());
}

TEST_F(SearchSessionTest, MatchCaseAndWholeWordChangeTheCount) {
    set_text("Abc abc ABC abcd");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("abc"));
    wait_for_count(session, 4);
    EXPECT_EQ(session.count(), 4);
    session.set_options(plain("abc", true));
    wait_for_count(session, 2);
    EXPECT_EQ(session.count(), 2);
    session.set_options(plain("abc", false, true));
    wait_for_count(session, 3);
    EXPECT_EQ(session.count(), 3);
    session.set_options(plain("abc", true, true));
    wait_for_count(session, 1);
    EXPECT_EQ(session.count(), 1);
}

TEST_F(SearchSessionTest, RegularExpressionIsOnlyUsedWhenTheOptionIsOn) {
    set_text("a1 b22 c333");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(regex_of("\\d+"));
    wait_for_count(session, 3);
    EXPECT_EQ(session.count(), 3);
    session.set_options(plain("\\d+"));
    wait_for_count(session, 0);
    EXPECT_EQ(session.count(), 0);
}

TEST_F(SearchSessionTest, WholeWordKeepsAnAlternationInsideTheWordBoundaries) {
    set_text("foobar foo");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(regex_of("foo|bar", true));
    wait_for_count(session, 1);
    EXPECT_EQ(session.count(), 1);
    FindResult result = session.find_next();
    EXPECT_TRUE(result.found);
    EXPECT_EQ(selection_start(), 7);
    EXPECT_EQ(selection_end(), 10);
}

TEST_F(SearchSessionTest, AnInvalidPatternSearchesNothingAndSaysWhy) {
    set_text("a(b");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(regex_of("("));
    EXPECT_TRUE(session.error().has_value());
    EXPECT_FALSE(session.active());
    EXPECT_FALSE(session.searching());
    EXPECT_EQ(session.count(), 0);
    EXPECT_FALSE(session.find_next().found);
    session.set_options(plain("("));
    EXPECT_FALSE(session.error().has_value());
    EXPECT_TRUE(session.active());
    wait_for_count(session, 1);
    EXPECT_EQ(session.count(), 1);
    EXPECT_TRUE(session.find_next().found);
}

TEST_F(SearchSessionTest, AnEmptyTextSwitchesTheSearchOff) {
    set_text("ab ab");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("ab"));
    wait_for_count(session, 2);
    EXPECT_EQ(session.count(), 2);
    session.set_options(plain(""));
    EXPECT_FALSE(session.active());
    EXPECT_FALSE(session.searching());
    EXPECT_EQ(session.count(), 0);
    EXPECT_FALSE(session.find_next().found);
}

TEST_F(SearchSessionTest, FindNextVisitsTheMatchesInOrderAndWrapsAtTheEnd) {
    set_text("ab ab ab");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("ab"));
    FindResult result = session.find_next();
    EXPECT_TRUE(result.found);
    EXPECT_FALSE(result.wrapped);
    EXPECT_EQ(selection_start(), 0);
    EXPECT_EQ(selection_end(), 2);
    EXPECT_EQ(cursor(), 2);
    result = session.find_next();
    EXPECT_TRUE(result.found);
    EXPECT_FALSE(result.wrapped);
    EXPECT_EQ(selection_start(), 3);
    EXPECT_EQ(selection_end(), 5);
    result = session.find_next();
    EXPECT_TRUE(result.found);
    EXPECT_FALSE(result.wrapped);
    EXPECT_EQ(selection_start(), 6);
    EXPECT_EQ(selection_end(), 8);
    result = session.find_next();
    EXPECT_TRUE(result.found);
    EXPECT_TRUE(result.wrapped);
    EXPECT_EQ(selection_start(), 0);
    EXPECT_EQ(selection_end(), 2);
}

TEST_F(SearchSessionTest, FindPreviousVisitsTheMatchesBackwardsAndWrapsAtTheStart) {
    set_text("ab ab ab");
    select(8, 8);
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("ab"));
    FindResult result = session.find_previous();
    EXPECT_TRUE(result.found);
    EXPECT_FALSE(result.wrapped);
    EXPECT_EQ(selection_start(), 6);
    EXPECT_EQ(selection_end(), 8);
    EXPECT_EQ(cursor(), 6);
    result = session.find_previous();
    EXPECT_TRUE(result.found);
    EXPECT_FALSE(result.wrapped);
    EXPECT_EQ(selection_start(), 3);
    result = session.find_previous();
    EXPECT_TRUE(result.found);
    EXPECT_FALSE(result.wrapped);
    EXPECT_EQ(selection_start(), 0);
    result = session.find_previous();
    EXPECT_TRUE(result.found);
    EXPECT_TRUE(result.wrapped);
    EXPECT_EQ(selection_start(), 6);
    EXPECT_EQ(selection_end(), 8);
}

TEST_F(SearchSessionTest, TheSearchStartsFromTheCurrentSelection) {
    set_text("ab ab ab");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("ab"));
    select(3, 5);
    EXPECT_TRUE(session.find_next().found);
    EXPECT_EQ(selection_start(), 6);
    select(3, 5);
    EXPECT_TRUE(session.find_previous().found);
    EXPECT_EQ(selection_start(), 0);
}

TEST_F(SearchSessionTest, NothingFoundLeavesTheSelectionAlone) {
    set_text("ab ab");
    select(1, 2);
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("zz"));
    FindResult result = session.find_next();
    EXPECT_FALSE(result.found);
    EXPECT_FALSE(result.wrapped);
    result = session.find_previous();
    EXPECT_FALSE(result.found);
    EXPECT_FALSE(result.wrapped);
    EXPECT_EQ(selection_start(), 1);
    EXPECT_EQ(selection_end(), 2);
}

TEST_F(SearchSessionTest, TheOnlyMatchIsFoundAgainAsWrapped) {
    set_text("xx ab xx");
    select(3, 5);
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("ab"));
    FindResult result = session.find_next();
    EXPECT_TRUE(result.found);
    EXPECT_TRUE(result.wrapped);
    EXPECT_EQ(selection_start(), 3);
    result = session.find_previous();
    EXPECT_TRUE(result.found);
    EXPECT_TRUE(result.wrapped);
    EXPECT_EQ(selection_start(), 3);
    EXPECT_EQ(selection_end(), 5);
}

TEST_F(SearchSessionTest, ThePositionNamesTheSelectedMatch) {
    set_text("ab ab ab");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("ab"));
    wait_for_count(session, 3);
    select(3, 5);
    EXPECT_EQ(session.position(), 2);
    select(0, 2);
    EXPECT_EQ(session.position(), 1);
    select(0, 0);
    EXPECT_EQ(session.position(), 0);
    select(4, 5);
    EXPECT_EQ(session.position(), 0);
}

TEST_F(SearchSessionTest, TheCountFollowsEditsOfTheBuffer) {
    set_text("ab ab");
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("ab"));
    wait_for_count(session, 2);
    EXPECT_EQ(session.count(), 2);
    type_in(document(), "ab ");
    wait_for_count(session, 3);
    EXPECT_EQ(session.count(), 3);
}

TEST_F(SearchSessionTest, TheCallbackHearsAboutTheCount) {
    set_text("ab ab ab");
    Shown shown;
    SearchSession session(*document_, shown);
    int calls = 0;
    session.set_on_count_changed([&calls] { ++calls; });
    session.set_options(plain("ab"));
    wait_for_count(session, 3);
    EXPECT_GT(calls, 0);
}

TEST_F(SearchSessionTest, ADestroyedSessionLeavesTheBufferAlone) {
    set_text("ab ab ab");
    int calls = 0;
    {
        Shown shown;
        SearchSession session(*document_, shown);
        session.set_on_count_changed([&calls] { ++calls; });
        session.set_options(plain("ab"));
        wait_for_count(session, 3);
    }
    const int before = calls;
    type_in(document(), "ab ");
    for (int i = 0; i < 100; ++i) {
        g_main_context_iteration(nullptr, FALSE);
    }
    EXPECT_EQ(calls, before);
}

// GtkSourceView took a minute for one letter beside 2,000 matches that touch.
TEST_F(SearchSessionTest, AnEditBesideManyTouchingMatchesTakesNoTime) {
    set_text(std::string(3000, 'x').c_str());
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("x"));
    wait_for_count(session, 3000);
    ASSERT_EQ(session.count(), 3000);
    const gint64 start = g_get_monotonic_time();
    for (const int at : {0, 1500, 3002}) {
        int place = at;
        document().replace(place, place, "a");
        for (int i = 0; i < 50; ++i) {
            g_main_context_iteration(nullptr, FALSE);
        }
    }
    EXPECT_TRUE(session.find_next().found); // while the count waits, a search does not
    wait_for_count(session, 3000);
    EXPECT_EQ(session.count(), 3000);
    EXPECT_LT(g_get_monotonic_time() - start, 3 * G_USEC_PER_SEC);
}

// GtkSourceView looked through the whole line for it: seconds for 1,000 of them (GUI-8, GUI-10).
TEST_F(SearchSessionTest, InALineOfManyTouchingMatchesNothingTakesLong) {
    set_text(("key: " + std::string(5000, 'x') + " end").c_str());
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("x"));
    wait_for_count(session, 5000);
    const gint64 start = g_get_monotonic_time();
    int end = document().characters();
    document().replace(end, end, "a");
    wait_for_count(session, 5000);
    select(5005, 5005);
    for (int i = 0; i < 100; ++i) {
        ASSERT_TRUE(session.find_previous().found);
        EXPECT_EQ(session.position(), 5000 - i);
    }
    EXPECT_LT(g_get_monotonic_time() - start, 2 * G_USEC_PER_SEC);
}

// The same beside the end of what is deleted, and before the first search has ended.
TEST_F(SearchSessionTest, ADeletionUpToTouchingMatchesTakesNoTime) {
    set_text(("foo\n" + std::string(1200, 'x') + "\n").c_str());
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("x"));
    wait_for_count(session, 1200);
    const gint64 start = g_get_monotonic_time();
    int from = 2;
    const int to = 4;
    document().replace(from, to, "");
    wait_for_count(session, 1200);
    EXPECT_EQ(session.count(), 1200);
    std::string lines = std::string(1200, 'x') + "\n";
    for (int i = 0; i < 100000; ++i) {
        lines += "some more words on a line\n";
    }
    set_text(lines.c_str());
    for (int i = 0; i < 20; ++i) {
        g_main_context_iteration(nullptr, FALSE);
    }
    ASSERT_TRUE(session.searching());
    from = 600;
    document().replace(from, from, "a");
    EXPECT_LT(g_get_monotonic_time() - start, 5 * G_USEC_PER_SEC);
}

TEST_F(SearchSessionTest, TypingBesideTheMatchesKeepsTheCount) {
    std::string lines;
    for (int i = 0; i < 300; ++i) {
        lines += "a comment\n";
    }
    set_text(lines.c_str());
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("comment"));
    wait_for_count(session, 300);
    document().replace(1, 1, "b");
    for (int i = 0; i < 100; ++i) {
        g_main_context_iteration(nullptr, FALSE);
    }
    EXPECT_FALSE(session.searching());
    EXPECT_EQ(session.count(), 300);
}

TEST_F(SearchSessionTest, APatternForPlacesOnlySaysSo) {
    set_text("ab\n");
    Shown shown;
    SearchSession session(*document_, shown);
    for (const char* text : {"^", "$", "(?=b)", "$(?=\\n)"}) {
        session.set_options(regex_of(text));
        wait_for_count(session, 0);
        EXPECT_TRUE(session.places_only()) << text;
    }
    for (const char* text : {"c", "(?=c)"}) {
        session.set_options(regex_of(text));
        wait_for_count(session, 0);
        EXPECT_FALSE(session.places_only()) << text;
    }
    type_in(document(), "c");
    wait_for_count(session, 0);
    EXPECT_TRUE(session.places_only());
}

// The review of 0.9.2: each edit of a Redo moved all matches behind it, 47 seconds for 60,000.
TEST_F(SearchSessionTest, UndoAndRedoOfThousandsOfEditsTakeNoTime) {
    std::string text;
    for (int i = 0; i < 60000; ++i) {
        text += "foo\n"; // in lines of their own: GTK is slow in one very long line
    }
    set_text(text.c_str());
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_options(plain("foo"));
    wait_for_count(session, 60000);
    ASSERT_TRUE(session.begin_replace_run("foobar", 0, 240000));
    while (!session.replace_run_slice(0, 0).finished) {
    }
    EXPECT_EQ(session.end_replace_run().count, 60000U);
    wait_for_count(session, 60000);
    const gint64 start = g_get_monotonic_time();
    document().undo();
    document().redo();
    EXPECT_LT(g_get_monotonic_time() - start, 5 * G_USEC_PER_SEC);
    EXPECT_TRUE(session.searching());
    wait_for_count(session, 60000);
    EXPECT_EQ(session.count(), 60000);
}

// A pattern that finds nothing for a long time holds nothing up: the match is selected when it is
// known, unless the person has gone on meanwhile.
TEST_F(SearchSessionTest, ASlowPatternIsFoundLater) {
    std::string text = "start\n";
    while (text.size() < 150000) {
        text += "some ordinary words in a line of sixty characters or about so\n";
    }
    const int length = static_cast<int>(text.size());
    set_text((text + "a b c!\n").c_str());
    Shown shown;
    SearchSession session(*document_, shown);
    int later = 0;
    FindResult last;
    session.set_on_found_later([&](const FindResult& result) {
        ++later;
        last = result;
    });
    session.set_moment_us(50000);
    session.set_options(regex_of("\\w+.*\\w+.*\\w+.*!$"));
    const gint64 start = g_get_monotonic_time();
    const FindResult first = session.find_next();
    EXPECT_LT(g_get_monotonic_time() - start, 4 * G_USEC_PER_SEC);
    EXPECT_TRUE(first.later);
    EXPECT_FALSE(first.found);
    EXPECT_EQ(later, 0);
    const gint64 end = g_get_monotonic_time() + 120 * G_USEC_PER_SEC;
    while (later == 0 && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, TRUE);
    }
    EXPECT_EQ(later, 1);
    EXPECT_TRUE(last.found);
    EXPECT_FALSE(last.wrapped);
    EXPECT_EQ(selection_start(), length);
    EXPECT_EQ(session.count(), 1);
}

TEST_F(SearchSessionTest, AFindThatComesTooLateSelectsNothing) {
    std::string text;
    while (text.size() < 150000) {
        text += "some ordinary words in a line of sixty characters or about so\n";
    }
    set_text((text + "a b c!\n").c_str());
    Shown shown;
    SearchSession session(*document_, shown);
    bool called = false;
    session.set_on_found_later([&called](const FindResult&) { called = true; });
    session.set_moment_us(50000);
    session.set_options(regex_of("\\w+.*\\w+.*\\w+.*!$"));
    ASSERT_TRUE(session.find_next().later);
    select(3, 5);
    const gint64 end = g_get_monotonic_time() + 120 * G_USEC_PER_SEC;
    while (session.searching() && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, TRUE);
    }
    EXPECT_EQ(session.count(), 1);
    EXPECT_FALSE(called);
    EXPECT_EQ(selection_start(), 3);
}

// Thousands of places without a character are no reason to hold the window either.
TEST_F(SearchSessionTest, FindDoesNotGoThroughEveryPlaceWithoutText) {
    set_text(std::string(3000000, 'a').c_str());
    Shown shown;
    SearchSession session(*document_, shown);
    session.set_moment_us(50000);
    session.set_options(regex_of("z*"));
    const gint64 start = g_get_monotonic_time();
    const FindResult result = session.find_next();
    EXPECT_TRUE(result.later || g_get_monotonic_time() - start < 500000);
    EXPECT_LT(g_get_monotonic_time() - start, 2 * G_USEC_PER_SEC);
    EXPECT_TRUE(session.find_previous().later || !session.searching());
}

} // namespace
