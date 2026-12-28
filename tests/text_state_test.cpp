// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the text in pieces: compared with a plain row of characters through random edits, with
// every old state as it was.

#include "text/text_state.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace {

using vermilion::TextState;

// A text as a row of characters, each a string of its own.
struct Row {
    std::vector<std::string> of;

    std::string piece(int from, int to) const {
        std::string text;
        for (int i = from; i < to; ++i) {
            text += of[static_cast<std::size_t>(i)];
        }
        return text;
    }
    int size() const { return static_cast<int>(of.size()); }
};

std::vector<std::string> letters_of(const std::string& text) {
    std::vector<std::string> all;
    for (const char c : text) {
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) {
            all.emplace_back();
        }
        all.back() += c;
    }
    return all;
}

class TextStateTest : public ::testing::Test {
protected:
    int upto(int most) { return static_cast<int>(random_() % static_cast<unsigned>(most + 1)); }

    std::vector<std::string> some(int count) {
        const char* const kinds[] = {
            "a", "b", " ", "\n", "\xc3\xa9", "\xe6\x97\xa5", "\xf0\x9f\x98\x80"};
        std::vector<std::string> made;
        for (int i = 0; i < count; ++i) {
            made.emplace_back(kinds[upto(6)]);
        }
        return made;
    }

    void expect_same(const TextState& state, const Row& row) {
        ASSERT_TRUE(state.sound());
        ASSERT_EQ(state.characters(), row.size());
        ASSERT_EQ(state.all(), row.piece(0, row.size()));
        ASSERT_EQ(state.bytes(), state.all().size());
    }

    // Everything that can be asked, at one place.
    void expect_answers(const TextState& state, const Row& row, int at) {
        const auto place = row.of.begin() + at;
        const int line = static_cast<int>(std::count(row.of.begin(), place, "\n"));
        ASSERT_EQ(state.line_of(at), line) << at;
        const auto before = std::find(std::make_reverse_iterator(place), row.of.rend(), "\n");
        ASSERT_EQ(state.line_start(line), static_cast<int>(row.of.rend() - before)) << at;
        ASSERT_EQ(state.starts_line(at), at == 0 || *(place - 1) == "\n") << at;
        const int to = std::min(at + upto(3000), row.size());
        ASSERT_EQ(state.piece(at, to), row.piece(at, to)) << at << " to " << to;
    }

    std::mt19937 random_{17};
};

TEST_F(TextStateTest, AnyEditsGiveTheSameTextAndLeaveTheOldOnes) {
    for (int round = 0; round < 12; ++round) {
        Row row{some(upto(round % 3 == 0 ? 3 : 9000))};
        TextState state(row.piece(0, row.size()));
        std::vector<std::pair<TextState, std::string>> old;
        for (int step = 0; step < 250; ++step) {
            const int from = upto(row.size());
            const int most = upto(9) == 0 ? row.size() : 40;
            const int to = from + upto(std::min(row.size() - from, most));
            const std::vector<std::string> with = some(upto(9) == 0 ? upto(4000) : upto(12));
            if (step % 25 == 0) {
                old.emplace_back(state, state.all());
            }
            state = state.replaced(from, to, Row{with}.piece(0, static_cast<int>(with.size())));
            row.of.erase(row.of.begin() + from, row.of.begin() + to);
            row.of.insert(row.of.begin() + from, with.begin(), with.end());
            expect_same(state, row);
            expect_answers(state, row, upto(row.size()));
            if (HasFatalFailure()) {
                FAIL() << "round " << round << ", step " << step;
            }
        }
        expect_answers(state, row, 0);
        expect_answers(state, row, row.size());
        for (const auto& [then, text] : old) {
            ASSERT_EQ(then.all(), text);
        }
    }
}

TEST_F(TextStateTest, AnEmptyTextIsOneLine) {
    const TextState empty;
    EXPECT_EQ(empty.characters(), 0);
    EXPECT_EQ(empty.lines(), 1);
    EXPECT_EQ(empty.line_of(0), 0);
    EXPECT_EQ(empty.line_start(0), 0);
    EXPECT_EQ(empty.line_start(1), 0);
    EXPECT_TRUE(empty.starts_line(0));
    EXPECT_EQ(empty.piece(0, 0), "");
    EXPECT_TRUE(empty.replaced(0, 0, "").sound());
    const TextState one = empty.replaced(0, 0, "a\n");
    EXPECT_EQ(one.lines(), 2);
    EXPECT_EQ(one.line_of(2), 1);
    EXPECT_EQ(one.line_start(1), 2);
    EXPECT_EQ(one.line_start(2), 2); // there is none: the end
    EXPECT_TRUE(one.replaced(0, 2, "").all().empty());
}

TEST_F(TextStateTest, APlaceOutsideIsTheNearerEnd) {
    const TextState state("one\ntwo");
    EXPECT_EQ(state.piece(-5, 2), "on");
    EXPECT_EQ(state.piece(5, 99), "wo");
    EXPECT_EQ(state.piece(5, 3), "");
    EXPECT_EQ(state.line_of(-1), 0);
    EXPECT_EQ(state.line_of(99), 1);
    EXPECT_FALSE(state.starts_line(99));
    EXPECT_EQ(state.line_start(-1), 0);
    EXPECT_EQ(state.replaced(5, 99, "").all(), "one\nt");
    EXPECT_EQ(state.replaced(99, 3, "!").all(), "one\ntwo!");
}

TEST_F(TextStateTest, ReadingStopsWhenItIsToldTo) {
    const TextState state(std::string(100000, 'x'));
    int parts = 0;
    state.read(10, 90000, [&parts](std::string_view part) {
        EXPECT_FALSE(part.empty());
        return ++parts < 3;
    });
    EXPECT_EQ(parts, 3);
}

// Typing goes on at one place for long: the tree has to stay low.
TEST_F(TextStateTest, ManyLettersAtOnePlace) {
    TextState state(std::string(2000, 'x'));
    std::string text = state.all();
    for (int i = 0; i < 20000; ++i) {
        state = state.replaced(1000 + i, 1000 + i, "y");
    }
    text.insert(1000, std::string(20000, 'y'));
    EXPECT_TRUE(state.sound());
    EXPECT_EQ(state.all(), text);
    for (int i = 0; i < 20000; ++i) {
        state = state.replaced(1000, 1001, "");
    }
    EXPECT_TRUE(state.sound());
    EXPECT_EQ(state.all(), std::string(2000, 'x'));
}

// What is the same at both ends is shared, and never half a character of it.
TEST_F(TextStateTest, ATextMadeAnewIsTheOtherTextAndToldAsOneChange) {
    std::mt19937 random(11);
    const std::string letters[] = {"a", "b", "\n", "\xc3\xa9", "\xc3\xa8", "\xe6\x97\xa5"};
    const auto some = [&](int most) {
        std::string text;
        for (unsigned i = random() % static_cast<unsigned>(most); i > 0; --i) {
            text += letters[random() % 6];
        }
        return text;
    };
    for (int round = 0; round < 3000; ++round) {
        const std::string front = some(12);
        const std::string back = some(12);
        const TextState before(front + some(6) + back);
        const std::string text = front + some(6) + back;
        const TextState after = before.remade(TextState(text));
        ASSERT_EQ(after.all(), text);
        ASSERT_TRUE(after.sound());
        const vermilion::TextChange change = vermilion::change_between(before, after);
        ASSERT_EQ(before
                      .replaced(change.at, change.at + change.removed,
                                after.piece(change.at, change.at + change.added))
                      .all(),
                  text);
    }
    const TextState one("same");
    EXPECT_EQ(vermilion::change_between(one, one.remade(TextState("same"))),
              (vermilion::TextChange{4, 0, 0}));
}

// Compared piece by piece, with what both share passed over: the same answer as letter by letter.
TEST_F(TextStateTest, WhatChangedIsFoundBetweenAnyTwoTexts) {
    std::mt19937 random(12);
    const std::string letters[] = {"a", "b", "\n", "\xc3\xa9", "\xc3\xa8", "\xe6\x97\xa5"};
    const auto some = [&](unsigned most) {
        std::string text;
        for (unsigned i = random() % most; i > 0; --i) {
            text += letters[random() % 6];
        }
        return text;
    };
    for (int round = 0; round < 400; ++round) {
        const TextState before(some(9000));
        TextState after = before;
        for (unsigned edits = random() % 4; edits > 0; --edits) {
            const int from = static_cast<int>(random() % unsigned(before.characters() + 1));
            after = after.replaced(from, from + static_cast<int>(random() % 5), some(4));
        }
        if (round % 5 == 0) {
            after = TextState(after.all()); // shares nothing
        }
        const std::vector<std::string> a = letters_of(before.all());
        const std::vector<std::string> b = letters_of(after.all());
        const std::size_t shorter = std::min(a.size(), b.size());
        std::size_t front = 0;
        while (front < shorter && a[front] == b[front]) {
            ++front;
        }
        std::size_t back = 0;
        while (back < shorter - front && a[a.size() - 1 - back] == b[b.size() - 1 - back]) {
            ++back;
        }
        ASSERT_EQ(vermilion::change_between(before, after),
                  (vermilion::TextChange{static_cast<int>(front),
                                         static_cast<int>(a.size() - front - back),
                                         static_cast<int>(b.size() - front - back)}))
            << round;
        ASSERT_EQ(vermilion::same_text(before, after), a == b) << round;
        ASSERT_TRUE(vermilion::same_text(after, TextState(after.all())));
    }
}

} // namespace
