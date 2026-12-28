// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for the search session's Replace, and for Replace All run to the end in one go, no display.

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <cstddef>
#include <cstdint>
#include <random>
#include <string>
#include <tuple>
#include <vector>

#include "core/search_options.h"
#include "flow/search_session.h"
#include "gtkx/object_ptr.h"
#include "gtkx/string.h"
#include "ui/text_of_buffer.h"

namespace {

using vermilion::ReplaceResult;
using vermilion::SearchOptions;
using vermilion::SearchSession;
using vermilion::gtkx::ObjectPtr;
using vermilion::gtkx::take_string;
using vermilion::ui::SearchedBuffer;

SearchOptions plain(const std::string& text, bool match_case = false, bool whole_word = false) {
    SearchOptions options;
    options.text = text;
    options.match_case = match_case;
    options.whole_word = whole_word;
    return options;
}

SearchOptions regex_of(const std::string& text) {
    SearchOptions options;
    options.text = text;
    options.regex = true;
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

class SearchSessionReplaceTest : public ::testing::Test {
protected:
    void SetUp() override {
        buffer_ = ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
    }

    GtkTextBuffer* text_buffer() const { return GTK_TEXT_BUFFER(buffer_.get()); }

    // Replaces the text with an empty undo history and puts the cursor at the start.
    void set_text(const char* text) {
        gtk_text_buffer_begin_irreversible_action(text_buffer());
        gtk_text_buffer_set_text(text_buffer(), text, -1);
        gtk_text_buffer_end_irreversible_action(text_buffer());
        select(0, 0);
    }

    std::string text() const {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_bounds(text_buffer(), &start, &end);
        return take_string(gtk_text_buffer_get_text(text_buffer(), &start, &end, TRUE));
    }

    // Selects the characters from offset `from` to offset `to` (the cursor ends at `to`).
    void select(int from, int to) {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_iter_at_offset(text_buffer(), &start, from);
        gtk_text_buffer_get_iter_at_offset(text_buffer(), &end, to);
        gtk_text_buffer_select_range(text_buffer(), &end, &start);
    }

    int selection_start() const {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_selection_bounds(text_buffer(), &start, &end);
        return gtk_text_iter_get_offset(&start);
    }

    int selection_end() const {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_selection_bounds(text_buffer(), &start, &end);
        return gtk_text_iter_get_offset(&end);
    }

    bool can_undo() const { return gtk_text_buffer_get_can_undo(text_buffer()) != FALSE; }

    // Replace All over the characters from offset `from` up to offset `to`, as the controller's
    // job does it but all at once: one run, slices until nothing is left, then the end of the run.
    // Returns the number of matches replaced; 0 when the run is refused.
    static std::uint64_t replace_range(SearchSession& session, const std::string& replacement,
                                       int from, int to) {
        if (!session.begin_replace_run(replacement, from, to)) {
            return 0;
        }
        for (int i = 0; i < 10000 && !session.replace_run_slice(0, 0).finished; ++i) {
        }
        return session.end_replace_run().count;
    }

    // The same over the whole text.
    std::uint64_t replace_whole(SearchSession& session, const std::string& replacement) const {
        return replace_range(session, replacement, 0,
                             gtk_text_buffer_get_char_count(text_buffer()));
    }

    ObjectPtr<GtkTextBuffer> buffer_;
};

// No wait for the scan in the first tests: Replace has to work before the count is known.
TEST_F(SearchSessionReplaceTest, ReplaceReplacesTheSelectedMatchAndSelectsTheNext) {
    set_text("ab ab ab");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("ab"));
    select(0, 2);
    const ReplaceResult result = session.replace("X");
    EXPECT_FALSE(result.refused);
    EXPECT_TRUE(result.replaced);
    EXPECT_TRUE(result.next.found);
    EXPECT_FALSE(result.next.wrapped);
    EXPECT_EQ(text(), "X ab ab");
    EXPECT_EQ(selection_start(), 2);
    EXPECT_EQ(selection_end(), 4);
}

TEST_F(SearchSessionReplaceTest, ReplaceOnANonMatchOnlySelectsTheNext) {
    set_text("ab ab ab");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("ab"));
    select(1, 2);
    ReplaceResult result = session.replace("X");
    EXPECT_FALSE(result.refused);
    EXPECT_FALSE(result.replaced);
    EXPECT_TRUE(result.next.found);
    EXPECT_EQ(text(), "ab ab ab");
    EXPECT_EQ(selection_start(), 3);
    EXPECT_EQ(selection_end(), 5);
    select(0, 0);
    result = session.replace("X");
    EXPECT_FALSE(result.replaced);
    EXPECT_TRUE(result.next.found);
    EXPECT_EQ(text(), "ab ab ab");
    EXPECT_EQ(selection_start(), 0);
    EXPECT_EQ(selection_end(), 2);
}

TEST_F(SearchSessionReplaceTest, ReplaceOfTheLastMatchWrapsToTheFirst) {
    set_text("ab ab ab");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("ab"));
    select(6, 8);
    const ReplaceResult result = session.replace("X");
    EXPECT_TRUE(result.replaced);
    EXPECT_TRUE(result.next.found);
    EXPECT_TRUE(result.next.wrapped);
    EXPECT_EQ(text(), "ab ab X");
    EXPECT_EQ(selection_start(), 0);
    EXPECT_EQ(selection_end(), 2);
}

TEST_F(SearchSessionReplaceTest, ReplaceOfTheOnlyMatchLeavesTheCursorAfterIt) {
    set_text("xx ab xx");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("ab"));
    select(3, 5);
    const ReplaceResult result = session.replace("cd");
    EXPECT_TRUE(result.replaced);
    EXPECT_FALSE(result.next.found);
    EXPECT_FALSE(result.next.wrapped);
    EXPECT_EQ(text(), "xx cd xx");
    EXPECT_EQ(selection_start(), 5);
    EXPECT_EQ(selection_end(), 5);
}

TEST_F(SearchSessionReplaceTest, EachReplaceIsOneUndoStep) {
    set_text("ab ab ab");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("ab"));
    select(0, 2);
    EXPECT_FALSE(can_undo());
    EXPECT_TRUE(session.replace("X").replaced);
    EXPECT_TRUE(session.replace("X").replaced);
    EXPECT_EQ(text(), "X X ab");
    gtk_text_buffer_undo(text_buffer());
    EXPECT_EQ(text(), "X ab ab");
    gtk_text_buffer_undo(text_buffer());
    EXPECT_EQ(text(), "ab ab ab");
    EXPECT_FALSE(can_undo());
}

TEST_F(SearchSessionReplaceTest, ReplaceUsesGroupsWhenRegularExpressionIsOn) {
    set_text("a1 b2");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(regex_of("([a-z])(\\d)"));
    select(0, 2);
    const ReplaceResult result = session.replace("\\2\\1");
    EXPECT_TRUE(result.replaced);
    EXPECT_EQ(text(), "1a b2");
    EXPECT_EQ(selection_start(), 3);
    EXPECT_EQ(selection_end(), 5);
}

TEST_F(SearchSessionReplaceTest, ReplaceIsLiteralWhenRegularExpressionIsOff) {
    set_text("a.b");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("."));
    select(1, 2);
    EXPECT_TRUE(session.replace("\\1\\n").replaced);
    EXPECT_EQ(text(), "a\\1\\nb");
}

TEST_F(SearchSessionReplaceTest, ReplaceIsRefusedForABadPatternOrReplacement) {
    set_text("a a");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(regex_of("("));
    ReplaceResult result = session.replace("x");
    EXPECT_TRUE(result.refused);
    EXPECT_FALSE(result.replaced);
    EXPECT_FALSE(result.next.found);
    session.set_options(regex_of("a"));
    select(0, 1);
    result = session.replace("\\e");
    EXPECT_TRUE(result.refused);
    EXPECT_FALSE(result.replaced);
    session.set_options(regex_of("(a)"));
    result = session.replace("\\2");
    EXPECT_TRUE(result.refused);
    EXPECT_FALSE(result.replaced);
    EXPECT_EQ(text(), "a a");
    EXPECT_FALSE(can_undo());
}

TEST_F(SearchSessionReplaceTest, ReplaceAllReplacesEveryMatchInOneUndoStep) {
    set_text("ab ab ab");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("ab"));
    EXPECT_EQ(replace_whole(session, "X"), 3u);
    EXPECT_EQ(text(), "X X X");
    EXPECT_TRUE(can_undo());
    gtk_text_buffer_undo(text_buffer());
    EXPECT_EQ(text(), "ab ab ab");
    EXPECT_FALSE(can_undo());
}

TEST_F(SearchSessionReplaceTest, ReplaceAllKeepsMatchCaseAndWholeWord) {
    set_text("Abc abc abcd ABC");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("abc", false, true));
    EXPECT_EQ(replace_whole(session, "X"), 3u);
    EXPECT_EQ(text(), "X X abcd X");
    set_text("Abc abc abcd ABC");
    session.set_options(plain("abc", true, false));
    EXPECT_EQ(replace_whole(session, "X"), 2u);
    EXPECT_EQ(text(), "Abc X Xd ABC");
}

TEST_F(SearchSessionReplaceTest, ReplaceAllWithGroupsAndWithAnEmptyReplacement) {
    set_text("a1 b2 c3");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(regex_of("(\\w)(\\d)"));
    EXPECT_EQ(replace_whole(session, "\\2\\1"), 3u);
    EXPECT_EQ(text(), "1a 2b 3c");
    set_text("a-b-c");
    session.set_options(plain("-"));
    EXPECT_EQ(replace_whole(session, ""), 2u);
    EXPECT_EQ(text(), "abc");
}

TEST_F(SearchSessionReplaceTest, ReplaceAllWithNothingToReplaceChangesNothing) {
    set_text("ab ab");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("zz"));
    EXPECT_EQ(replace_whole(session, "X"), 0u);
    session.set_options(plain(""));
    EXPECT_EQ(replace_whole(session, "X"), 0u);
    EXPECT_EQ(replace_range(session, "X", 0, 5), 0u);
    EXPECT_EQ(text(), "ab ab");
}

TEST_F(SearchSessionReplaceTest, TheCountFollowsReplaceAll) {
    set_text("ab ab");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("ab"));
    wait_for_count(session, 2);
    EXPECT_EQ(session.count(), 2);
    EXPECT_EQ(replace_whole(session, "X"), 2u);
    wait_for_count(session, 0);
    EXPECT_EQ(session.count(), 0);
}

TEST_F(SearchSessionReplaceTest, TheReplacementIsNotSearchedAgain) {
    set_text("ab ab ab");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("ab"));
    EXPECT_EQ(replace_whole(session, "abab"), 3u);
    EXPECT_EQ(text(), "abab abab abab");
    set_text("ab ab ab");
    EXPECT_EQ(replace_range(session, "abab", 0, 5), 2u);
    EXPECT_EQ(text(), "abab abab ab");
}

TEST_F(SearchSessionReplaceTest, ReplaceInRangeOnlyTouchesMatchesWhollyInsideTheRange) {
    set_text("ab ab ab ab");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("ab"));
    EXPECT_EQ(replace_range(session, "X", 3, 8), 2u);
    EXPECT_EQ(text(), "ab X X ab");
    set_text("ab ab ab");
    EXPECT_EQ(replace_range(session, "X", 0, 4), 1u);
    EXPECT_EQ(text(), "X ab ab");
    set_text("ab ab ab");
    EXPECT_EQ(replace_range(session, "X", 1, 8), 2u);
    EXPECT_EQ(text(), "ab X X");
}

TEST_F(SearchSessionReplaceTest, ReplaceInRangeIsOneUndoStepAndSelectsTheRange) {
    set_text("ab ab ab");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("ab"));
    EXPECT_EQ(replace_range(session, "XYZ", 0, 5), 2u);
    EXPECT_EQ(text(), "XYZ XYZ ab");
    EXPECT_EQ(selection_start(), 0);
    EXPECT_EQ(selection_end(), 7);
    EXPECT_TRUE(can_undo());
    gtk_text_buffer_undo(text_buffer());
    EXPECT_EQ(text(), "ab ab ab");
    EXPECT_FALSE(can_undo());
}

TEST_F(SearchSessionReplaceTest, ReplaceInRangeClampsItsOffsets) {
    set_text("ab ab");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("ab"));
    EXPECT_EQ(replace_range(session, "X", 3, 3), 0u);
    EXPECT_EQ(replace_range(session, "X", 5, 2), 0u);
    EXPECT_EQ(text(), "ab ab");
    EXPECT_EQ(replace_range(session, "X", -5, 100), 2u);
    EXPECT_EQ(text(), "X X");
}

// Every line of a text, or of the whole lines that are selected, and no empty one behind them.
TEST_F(SearchSessionReplaceTest, PlacesWithoutACharacterAreReplacedInEveryLine) {
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    set_text("one\ntwo\n\nthree\n");
    session.set_options(regex_of("^"));
    EXPECT_EQ(replace_whole(session, "> "), 4u);
    EXPECT_EQ(text(), "> one\n> two\n> \n> three\n");
    set_text("one\ntwo\nthree\n");
    EXPECT_EQ(replace_range(session, "> ", 0, 8), 2u);
    EXPECT_EQ(text(), "> one\n> two\nthree\n");
    EXPECT_EQ(selection_end(), 12);
    set_text("one\ntwo\n");
    session.set_options(regex_of("$"));
    EXPECT_EQ(replace_whole(session, ";"), 2u);
    EXPECT_EQ(text(), "one;\ntwo;\n");
    set_text("one\ntwo");
    EXPECT_EQ(replace_whole(session, ";"), 2u);
    EXPECT_EQ(text(), "one;\ntwo;");
    set_text("one\ntwo\nthree");
    EXPECT_EQ(replace_range(session, ";", 0, 7), 2u);
    EXPECT_EQ(text(), "one;\ntwo;\nthree");
}

// Until 0.9.0 the run searched the text that it had changed.
TEST_F(SearchSessionReplaceTest, ReplaceAllNeverMatchesWhatItHasWritten) {
    struct Case {
        SearchOptions options;
        const char* text;
        const char* replacement;
        std::uint64_t count;
        const char* made;
    };
    SearchOptions blanks;
    blanks.text = "  ";
    SearchOptions semicolons;
    semicolons.text = ";;";
    const std::vector<Case> cases = {
        {regex_of("^    "), "f\n    if\n        y\n", "", 2, "f\nif\n    y\n"},
        {regex_of("^0"), "00012", "", 1, "0012"},
        {regex_of("(?<=b)a"), "baaa", "b", 1, "bbaa"},
        {blanks, "a    b c  d\nx  y", " ", 4, "a  b c d\nx y"},
        {semicolons, "one;;;;two;;three", ";", 3, "one;;two;three"},
        {regex_of(", ?"), "a, b,c,,d\ne,f", ";", 5, "a;b;c;;d\ne;f"},
        {regex_of("a(?!b)"), "aaa\nb a", "b", 4, "bbb\nb b"},
        {regex_of("foo(d)?"), "foofoo foo\nfoo", "bar", 4, "barbar bar\nbar"},
    };
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    for (const Case& one : cases) {
        set_text(one.text);
        session.set_options(one.options);
        EXPECT_EQ(replace_whole(session, one.replacement), one.count) << one.options.text;
        EXPECT_EQ(text(), one.made) << one.options.text;
        gtk_text_buffer_undo(text_buffer());
        EXPECT_EQ(text(), one.text) << one.options.text;
    }
}

TEST_F(SearchSessionReplaceTest, ReplaceAllDoesWhatGLibDoes) {
    std::mt19937 random(24);
    const std::vector<std::string> pieces = {"a", "b", " ", "\n", "\u00e4", ",", "    "};
    const std::vector<std::string> patterns = {"a+",      "^ +", ", ?",     "a(?!b)",  "(?<=b)a",
                                               "(a)(b)?", "\\n", "[^a\\n]", "\\n\\n+", "a.b"};
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    for (int round = 0; round < 400; ++round) {
        std::string content;
        for (std::size_t length = random() % 14; length > 0; --length) {
            content += pieces[random() % pieces.size()];
        }
        const std::string& pattern = patterns[random() % patterns.size()];
        const char* with = round % 2 == 0 ? "<\\0>" : "a ";
        g_autoptr(GRegex) regex =
            g_regex_new(pattern.c_str(), G_REGEX_MULTILINE, G_REGEX_MATCH_DEFAULT, nullptr);
        g_autofree gchar* wanted =
            g_regex_replace(regex, content.c_str(), -1, 0, with, G_REGEX_MATCH_DEFAULT, nullptr);
        set_text(content.c_str());
        SearchOptions options = regex_of(pattern.c_str());
        options.match_case = true;
        session.set_options(options);
        replace_whole(session, with);
        ASSERT_EQ(text(), wanted) << "text \"" << content << "\" pattern " << pattern;
    }
}

// The button goes from match to match of the text as it was, too.
TEST_F(SearchSessionReplaceTest, ReplaceTakesTheNextMatchOfTheTextAsItWas) {
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    set_text("        a\n    b\n");
    session.set_options(regex_of("^    "));
    ASSERT_TRUE(session.find_next().found);
    ReplaceResult result = session.replace("");
    EXPECT_TRUE(result.replaced);
    EXPECT_TRUE(result.next.found);
    EXPECT_FALSE(result.next.wrapped);
    EXPECT_EQ(selection_start(), 6);
    result = session.replace("");
    EXPECT_EQ(text(), "    a\nb\n");
    EXPECT_TRUE(result.next.wrapped);
    EXPECT_EQ(selection_start(), 0);
    set_text("a,,b,c");
    session.set_options(regex_of(", ?"));
    ASSERT_TRUE(session.find_next().found);
    for (int i = 0; i < 3; ++i) {
        EXPECT_TRUE(session.replace(";").replaced) << i;
    }
    EXPECT_EQ(text(), "a;;b;c");
}

// The replacement is an edit beside touching matches, which holds the search up for a moment.
TEST_F(SearchSessionReplaceTest, AfterTheLastOfManyTouchingMatchesComesTheFirst) {
    set_text(std::string(300, 'a').c_str());
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain("a"));
    wait_for_count(session, 300);
    select(299, 300);
    const ReplaceResult result = session.replace("b");
    EXPECT_TRUE(result.replaced);
    EXPECT_TRUE(result.next.found);
    EXPECT_TRUE(result.next.wrapped);
}

// The next press went by the pairs of the changed text, and passed over the match that was selected
// (GUI-4).
TEST_F(SearchSessionReplaceTest, OnePressAfterAnotherIsReplaceAll) {
    for (const auto& [text, pattern, with] :
         {std::tuple("one;;;;two", ";;", ";"), std::tuple("a    b", "  ", " "),
          std::tuple("xaaaax aa", "aa", "a")}) {
        set_text(text);
        SearchedBuffer searched(buffer_.get());
        SearchSession session(searched, searched);
        session.set_options(plain(pattern));
        ASSERT_TRUE(session.find_next().found);
        ReplaceResult result;
        do {
            result = session.replace(with);
            EXPECT_TRUE(result.replaced);
        } while (result.next.found && !result.next.wrapped);
        const std::string pressed = this->text();
        set_text(text);
        ASSERT_TRUE(
            session.begin_replace_run(with, 0, gtk_text_buffer_get_char_count(text_buffer())));
        while (!session.replace_run_slice(0, 0).finished) {
        }
        session.end_replace_run();
        EXPECT_EQ(pressed, this->text()) << text;
    }
}

TEST_F(SearchSessionReplaceTest, AnEditBetweenTwoPressesEndsThePlan) {
    set_text("ab;;;;cd");
    SearchedBuffer searched(buffer_.get());
    SearchSession session(searched, searched);
    session.set_options(plain(";;"));
    ASSERT_TRUE(session.find_next().found);
    EXPECT_TRUE(session.replace(";").replaced); // ab;[;;]cd
    GtkTextIter at;
    gtk_text_buffer_get_start_iter(text_buffer(), &at);
    gtk_text_buffer_insert(text_buffer(), &at, "x", 1);
    EXPECT_FALSE(session.replace(";").replaced); // the pairs of this text begin at the first one
    EXPECT_EQ(text(), "xab;;;cd");
}

// LB-82: on a busy machine the time for the next match runs out. Each Replace still replaces, and
// the next match is selected when it is found; nothing is skipped.
TEST_F(SearchSessionReplaceTest, EveryReplaceReplacesHoweverLittleTimeThereIs) {
    for (const bool regex : {false, true}) {
        for (const int size : {0, 300000}) {
            SCOPED_TRACE((regex ? "regex, " : "plain, ") + std::to_string(size));
            const std::string far(static_cast<std::size_t>(size), 'x');
            set_text(("one " + far + " one one\n" + far + "one two").c_str());
            SearchedBuffer searched(text_buffer());
            SearchSession session(searched, searched);
            session.set_options(regex ? regex_of("o[n]e") : plain("one"));
            wait_for_count(session, 4);
            ASSERT_TRUE(session.find_next().found);
            session.set_moment_us(-1);
            for (int left = 3; left >= 0; --left) {
                const ReplaceResult result = session.replace(";;;");
                EXPECT_TRUE(result.replaced) << left << " left";
                wait_for_count(session, left);
                EXPECT_EQ(selection_end() - selection_start(), left > 0 ? 3 : 0) << left << " left";
            }
            EXPECT_EQ(text(), ";;; " + far + " ;;; ;;;\n" + far + ";;; two");
        }
    }
}

} // namespace
