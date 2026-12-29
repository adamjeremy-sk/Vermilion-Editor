// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests that a place of a merge finds its lines again when they are taken away and put back.

#include <gtest/gtest.h>

#include <memory>
#include <random>
#include <string>
#include <vector>

#include "flow/code_edit.h"
#include "flow/merge_places.h"
#include "text/own_text.h"

namespace {

using vermilion::DiffPlace;
using vermilion::MergePlaces;
using vermilion::OwnText;

// "l0" to "l9", where line 5 is "mine", and the file has "theirs" there or nothing. After every
// step the document asks for the places, as a page does.
class MergePlacesMovesTest : public ::testing::Test {
protected:
    void start(bool deleted) {
        std::string theirs;
        std::string mine;
        for (int i = 0; i < 10; ++i) {
            const std::string line = "l" + std::to_string(i) + "\n";
            theirs += i != 5 ? line : deleted ? "" : "theirs\n";
            mine += i != 5 ? line : "mine\n";
        }
        text_.load(mine);
        places_.set(std::make_shared<const std::string>(theirs), mine,
                    {DiffPlace{5, deleted ? 5U : 6U, 5, 6}});
        places_.state();
        after_ = text_.listen_after([this] { places_.state(); });
    }

    int at(int line) const { return text_.line_start(line); }
    void cut(int first, int last) { text_.replace(at(first), at(last), {}); }

    void expect_at(std::size_t line, const char* what) {
        const std::vector<DiffPlace> now = places_.now(text_.all());
        ASSERT_EQ(now.size(), 1U) << what;
        EXPECT_EQ(now[0].b_begin, line) << what;
        EXPECT_EQ(now[0].b_end, line + 1) << what;
        EXPECT_EQ(places_.undecided(text_.all()), 1U) << what;
    }

    OwnText text_;
    MergePlaces places_{text_};
    std::unique_ptr<OwnText::Listener> after_;
};

TEST_F(MergePlacesMovesTest, ItGoesWithItsLinesWhereverTheyGo) {
    for (const bool deleted : {false, true}) {
        start(deleted);
        text_.select({at(5), at(5)});
        vermilion::move_lines(text_, false);
        expect_at(4, "up");
        vermilion::move_lines(text_, true);
        expect_at(5, "down again");
        vermilion::move_lines(text_, true);
        expect_at(6, "down");
        text_.undo();
        expect_at(5, "undone");
        text_.select({at(6), at(6)});
        vermilion::move_lines(text_, false);
        expect_at(6, "a neighbour moved over it");
        text_.undo();
        cut(5, 6);
        EXPECT_EQ(places_.undecided(text_.all()), deleted ? 0U : 1U); // it is as in the file
        text_.replace(at(5), at(5), "mine\n");
        expect_at(5, "cut and put back");
        cut(5, 6);
        text_.replace(at(8), at(8), "mine\n");
        expect_at(8, "cut and put elsewhere");
        text_.undo();
        text_.undo();
        expect_at(5, "both undone");
        cut(4, 7);
        text_.replace(at(4), at(4), "l4\nmine\nl6\n");
        expect_at(5, "cut with its neighbours");
        text_.replace(0, text_.characters(), text_.all());
        expect_at(5, "the whole text put in again");
        text_.replace(0, text_.characters(), "one more\n" + text_.all());
        expect_at(6, "the whole text with a line more");
    }
}

TEST_F(MergePlacesMovesTest, TheBreakBeforeItMayGoWithIt) {
    start(true);
    const int begin = at(5) - 1;
    text_.replace(begin, at(6) - 1, {}); // "\nmine"
    text_.replace(begin, begin, "\nmine");
    expect_at(5, "with the break before it");
}

TEST_F(MergePlacesMovesTest, WhatIsTypedInItsPlaceBelongsToIt) {
    for (const bool deleted : {false, true}) {
        start(deleted);
        text_.select({at(5), at(6)});
        for (const char* letter : {"a", "n", "e", "w", "\n"}) {
            text_.type(letter);
        }
        ASSERT_EQ(text_.piece(at(5), at(6)), "anew\n");
        expect_at(5, "typed anew");
    }
}

TEST_F(MergePlacesMovesTest, AnotherLineOfTheSameWordsIsNotIt) {
    start(true);
    text_.replace(at(1), at(1), "mine\n");
    expect_at(6, "copied elsewhere");
    cut(6, 7); // as the file has it
    text_.replace(at(2), at(2), "x\n");
    EXPECT_EQ(places_.undecided(text_.all()), 0U);
}

TEST_F(MergePlacesMovesTest, WhenNobodyCanTellItIsUndecided) {
    start(true);
    text_.replace(at(3), at(8), "quite\nanother\ntext\n");
    EXPECT_EQ(places_.undecided(text_.all()), 1U);
    text_.undo();
    expect_at(5, "undone");
}

TEST_F(MergePlacesMovesTest, TwoPlacesKeepTheirOrder) {
    text_.load("a\nmine\nb\nmine\nc\n");
    places_.set(std::make_shared<const std::string>("a\nb\nc\n"), text_.all(),
                {DiffPlace{1, 1, 1, 2}, DiffPlace{2, 2, 3, 4}});
    after_ = text_.listen_after([this] { places_.state(); });
    const std::string all = text_.all();
    text_.replace(0, text_.characters(), {});
    text_.replace(0, 0, all);
    std::vector<DiffPlace> now = places_.now(all);
    ASSERT_EQ(now.size(), 2U);
    EXPECT_EQ(now[0].b_begin, 1U);
    EXPECT_EQ(now[1].b_begin, 3U);
    // The first one goes below the second: which is which cannot be shown, but nothing is decided.
    cut(1, 2);
    text_.replace(at(3), at(3), "mine\n");
    EXPECT_GE(places_.undecided(text_.all()), 1U);
}

// Lines that land right above the next place are not of that one: a choice for it leaves them.
TEST_F(MergePlacesMovesTest, LinesThatLandAboveAnotherPlaceStayOfTheirOwn) {
    for (const bool pasted : {false, true}) {
        text_.load("a\nmine\nb\nmine two\nc\n");
        places_.set(std::make_shared<const std::string>("a\nb\nc\n"), text_.all(),
                    {DiffPlace{1, 1, 1, 2}, DiffPlace{2, 2, 3, 4}});
        after_ = text_.listen_after([this] { places_.state(); });
        if (pasted) {
            cut(1, 2);
            text_.replace(at(2), at(2), "mine\n");
        } else {
            text_.select({at(1), at(1)});
            vermilion::move_lines(text_, true);
        }
        ASSERT_EQ(text_.all(), "a\nb\nmine\nmine two\nc\n");
        const std::vector<DiffPlace> now = places_.now(text_.all());
        ASSERT_EQ(now.size(), 2U);
        EXPECT_EQ(now[0].b_begin, 2U);
        EXPECT_EQ(now[0].b_end, 3U);
        EXPECT_EQ(now[1].b_begin, 3U);
        EXPECT_EQ(now[1].b_end, 4U);
        EXPECT_EQ(places_.undecided(text_.all()), 2U);
        // Behind the other one it cannot be shown, and neither is decided; back again it can.
        text_.select({at(2), at(2)});
        vermilion::move_lines(text_, true);
        EXPECT_EQ(places_.undecided(text_.all()), 2U);
        std::size_t shown = 0;
        for (const DiffPlace& place : places_.now(text_.all())) {
            shown += place.b_end - place.b_begin;
        }
        EXPECT_EQ(shown, 1U) << "never the lines of both";
        vermilion::move_lines(text_, false);
        EXPECT_EQ(places_.now(text_.all())[0].b_begin, 2U);
    }
}

// Two lines that the file deleted, one here and one there: each keeps the place open, also when
// the other is deleted.
TEST_F(MergePlacesMovesTest, APlaceInPartsIsOpenWhileALineOfItStands) {
    text_.load("a\none\ntwo\nb\nc\n");
    places_.set(std::make_shared<const std::string>("a\nb\nc\n"), text_.all(),
                {DiffPlace{1, 1, 1, 3}});
    after_ = text_.listen_after([this] { places_.state(); });
    text_.select({at(2), at(2)});
    vermilion::move_lines(text_, false);
    vermilion::move_lines(text_, false); // two, a, one, b, c
    ASSERT_EQ(text_.all(), "two\na\none\nb\nc\n");
    for (const int line : {2, 0}) {
        const std::string gone = text_.piece(at(line), at(line + 1));
        cut(line, line + 1);
        EXPECT_EQ(places_.undecided(text_.all()), 1U) << "without " << gone;
        text_.replace(at(line), at(line), gone);
    }
    cut(2, 3);
    text_.replace(at(1), at(1), "one\n"); // together again, the other way round
    EXPECT_EQ(places_.now(text_.all())[0].b_end, 2U);
    cut(0, 2);
    EXPECT_EQ(places_.undecided(text_.all()), 0U) << "as the file has it";
}

// Whatever is moved about: while the document has the line, it is an undecided place.
TEST_F(MergePlacesMovesTest, RandomMovesNeverDecideIt) {
    for (unsigned seed = 0; seed < 300; ++seed) {
        std::mt19937 random(seed);
        start(true);
        std::string kept;
        for (int step = 0; step < 25; ++step) {
            const int lines = text_.line_of(text_.characters());
            const int line = static_cast<int>(random() % static_cast<unsigned>(lines));
            const int last = std::min(lines, line + 1 + static_cast<int>(random() % 3));
            if (!kept.empty()) {
                text_.replace(at(line), at(line), kept);
                kept.clear();
            } else if (random() % 4 == 0) {
                kept = text_.piece(at(line), at(last));
                cut(line, last);
            } else if (random() % 5 == 0) {
                text_.undo();
            } else {
                text_.select({at(line), at(last) - 1});
                vermilion::move_lines(text_, random() % 2 == 0);
            }
            const std::vector<DiffPlace> now = places_.now(text_.all());
            ASSERT_EQ(now.size(), 1U);
            if (now[0].b_end - now[0].b_begin > 1) {
                break; // what is put in at its start is in it, too
            }
            if (("\n" + text_.all()).find("\nmine\n") != std::string::npos) {
                ASSERT_EQ(places_.undecided(text_.all()), 1U)
                    << "seed " << seed << " step " << step << "\n"
                    << text_.all();
            }
        }
    }
}

} // namespace
