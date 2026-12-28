// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of a pasted text that comes late: what it replaces, and where it goes.

#include "flow/late_paste.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "text/own_text.h"

namespace {

using vermilion::LatePaste;
using vermilion::OwnText;
using vermilion::TextSelection;

struct Page {
    Page(const std::string& start, int from, int to) { put(start, from, to); }
    void put(const std::string& start, int from, int to) {
        text.load(start);
        text.select({from, to});
    }
    std::unique_ptr<LatePaste> ask(int at) {
        return std::make_unique<LatePaste>(text, at, [this] { return editable; });
    }

    OwnText text;
    bool editable = true;
};

// Only what was selected when the text was asked for is replaced: what is typed while it is on its
// way stays, wherever that is.
TEST(LatePasteTest, WhatIsTypedWhileAPasteIsOnItsWayStays) {
    struct Typed {
        int at;
        const char* text;
    };
    struct Way {
        std::vector<Typed> typed;
        const char* end;
    };
    const Way ways[] = {
        {{}, "one P three"},
        {{{4, "ab"}}, "one Pab three"},
        {{{5, "ab"}}, "one Pab three"},
        {{{7, "ab"}}, "one Pab three"},
        {{{5, "a"}, {7, "b"}, {4, "c"}}, "one Pcab three"},
        {{{5, "a"}, {6, "b"}}, "one Pab three"},
        {{{0, "a"}, {14, "b"}}, "aone P threeb"},
    };
    for (const Way& way : ways) {
        Page page("one two three", 4, 7);
        const auto paste = page.ask(7);
        for (const Typed& typed : way.typed) {
            page.text.replace(typed.at, typed.at, typed.text);
        }
        const std::string before = page.text.all();
        EXPECT_TRUE(paste->put_in("P"));
        EXPECT_EQ(page.text.all(), way.end);
        page.text.undo(); // one step
        EXPECT_EQ(page.text.all(), before);
    }
}

TEST(LatePasteTest, TheCursorComesBehindItOrStaysWhereItWent) {
    Page page("one two three", 4, 7);
    auto paste = page.ask(7);
    paste->put_in("12345");
    EXPECT_EQ(page.text.selection(), (TextSelection{9, 9}));
    EXPECT_EQ(paste->end(), 9);
    page.put("one two three", 4, 4);
    paste = page.ask(4);
    page.text.select({1, 2});
    paste->put_in("12345");
    EXPECT_EQ(page.text.selection(), (TextSelection{1, 2}));
    page.put("one two three", 0, 3);
    paste = page.ask(8); // a click beside what is selected
    paste->put_in("X");
    EXPECT_EQ(page.text.all(), "one two Xthree");
    EXPECT_EQ(page.text.selection(), (TextSelection{0, 3}));
}

TEST(LatePasteTest, TwoAtOnePlaceStandInTheOrderTheyWereAskedFor) {
    for (const bool later_first : {false, true}) {
        Page page("one two", 0, 3);
        const auto first = page.ask(3);
        const auto second = page.ask(3);
        (later_first ? second : first)->put_in(later_first ? "Y" : "X");
        (later_first ? first : second)->put_in(later_first ? "X" : "Y");
        EXPECT_EQ(page.text.all(), "XY two");
    }
}

// As when the file is read again: the text is locked, goes as a whole, and the cursor is put back.
TEST(LatePasteTest, AfterAReloadItGoesToTheCursor) {
    Page page("one two", 4, 4);
    const auto paste = page.ask(4);
    const auto early = page.ask(4);
    page.editable = false;
    page.put("ONE and two", 8, 8);
    EXPECT_FALSE(early->put_in("Y"));
    page.editable = true;
    EXPECT_TRUE(paste->put_in("X"));
    EXPECT_EQ(page.text.all(), "ONE and Xtwo");
}

TEST(LatePasteTest, OverATextThatIsGoneItReplacesNothingElse) {
    Page page("one two three", 4, 7);
    auto paste = page.ask(7);
    page.text.replace(4, 7, "2");
    paste->put_in("P");
    EXPECT_EQ(page.text.all(), "one P2 three");
    page.put("one two three", 0, 13);
    paste = page.ask(0);
    page.text.replace(0, 13, "");
    page.text.replace(0, 0, "new");
    paste->put_in("P");
    EXPECT_EQ(page.text.all(), "Pnew");
}

TEST(LatePasteTest, ATextThatIsReadStaysAsItIs) {
    Page page("ab", 1, 1);
    page.editable = false;
    EXPECT_TRUE(page.ask(1)->put_in("x")); // nothing was missed: it never could go in
    EXPECT_EQ(page.text.all(), "ab");
}

TEST(LatePasteTest, LineEndsOfOtherSystemsBecomeOurs) {
    EXPECT_EQ(vermilion::with_line_feeds("a\r\nb\rc\n\r\n\r"), "a\nb\nc\n\n\n");
    EXPECT_EQ(vermilion::with_line_feeds("\xc3\xa9"), "\xc3\xa9");
    EXPECT_EQ(vermilion::with_line_feeds(""), "");
    Page page("", 0, 0);
    page.ask(0)->put_in("a\r\nb");
    EXPECT_EQ(page.text.all(), "a\nb");
}

// The file was read again meanwhile, with other lines above and below: the text goes to the cursor.
TEST(LatePasteTest, OverAReloadItGoesToTheCursor) {
    vermilion::OwnText text;
    text.load("time 1\nhead\n\ntail\ncount 1\n");
    text.select({12, 12}); // the empty line
    bool editable = true;
    vermilion::LatePaste paste(text, 12, [&] { return editable; });
    editable = false; // as EditorPage::load_again() does
    text.read_again(vermilion::TextState("time 2\nhead\n\ntail\ncount 2\n"));
    editable = true;
    text.select({12, 12}); // the view's place is put back
    EXPECT_TRUE(paste.put_in("PASTED"));
    EXPECT_EQ(text.all(), "time 2\nhead\nPASTED\ntail\ncount 2\n");
}

} // namespace
