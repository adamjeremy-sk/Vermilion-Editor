// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the text of our own: its steps of Undo, its selection, and that who listens hears of
// every change.

#include "text/followed_range.h"
#include "text/own_text.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace {

using vermilion::EditedText;
using vermilion::OwnText;
using vermilion::TextSelection;

// Follows a text by what it is told alone: after every step it asks for the characters that came
// and has to have the same text.
class Follower {
public:
    explicit Follower(OwnText& text)
        : text_(text), has_(text.all()),
          changes_(text.listen([this](int at, int removed, int added) {
              const auto from = static_cast<std::size_t>(at);
              ASSERT_LE(from + static_cast<std::size_t>(removed), has_.size());
              has_.replace(from, static_cast<std::size_t>(removed),
                           std::string(static_cast<std::size_t>(added), '\0'));
          })) {}

    bool is_right() {
        const std::string now = text_.all();
        if (now.size() != has_.size()) {
            return false;
        }
        for (std::size_t i = 0; i < now.size(); ++i) {
            if (has_[i] != '\0' && has_[i] != now[i]) {
                return false;
            }
        }
        has_ = now;
        return true;
    }

private:
    OwnText& text_;
    std::string has_;
    std::unique_ptr<EditedText::Listener> changes_;
};

struct Then {
    std::string text;
    TextSelection selection;
};

TEST(OwnTextTest, UndoAndRedoGoThroughAnyEdits) {
    for (unsigned seed = 0; seed < 60; ++seed) {
        std::mt19937 random(seed);
        const auto upto = [&random](int most) {
            return static_cast<int>(random() % static_cast<unsigned>(most + 1));
        };
        OwnText text;
        text.load("one two\nthree\n");
        Follower follower(text);
        std::vector<Then> done{{text.all(), {}}}; // the text after each step
        std::size_t now = 0;
        std::vector<TextSelection> before{{}}; // the selection from before each step
        for (int step = 0; step < 300; ++step) {
            const auto edit = [&] {
                const int from = upto(text.characters());
                const int to = from + upto(std::min(text.characters() - from, 9));
                text.replace(from, to,
                             std::string(static_cast<std::size_t>(upto(6)), 'a' + upto(9)));
            };
            const int what = upto(9);
            if (what < 3 && now > 0) {
                ASSERT_TRUE(text.can_undo());
                text.undo();
                ASSERT_EQ(text.selection(), before[now]);
                --now;
            } else if (what < 5 && now + 1 < done.size()) {
                ASSERT_TRUE(text.can_redo());
                text.redo();
                ++now;
                ASSERT_EQ(text.selection(), done[now].selection);
            } else {
                text.select({upto(text.characters()), upto(text.characters())});
                const TextSelection selected = text.selection();
                const std::string old = text.all();
                const std::uint64_t number = text.number();
                if (what < 8) {
                    edit();
                } else {
                    text.begin_step();
                    for (int i = upto(8); i >= 0; --i) {
                        edit();
                        ASSERT_TRUE(!text.can_undo());
                    }
                    text.end_step();
                }
                if (text.number() == number) {
                    ASSERT_EQ(text.all(), old);
                    continue;
                }
                done.resize(now + 1);
                before.resize(now + 1);
                done.push_back({text.all(), text.selection()});
                before.push_back(selected);
                ++now;
                ASSERT_FALSE(text.can_redo());
            }
            ASSERT_EQ(text.all(), done[now].text) << "seed " << seed << ", step " << step;
            ASSERT_EQ(text.can_undo(), now > 0);
            ASSERT_EQ(text.modified(), now > 0);
            ASSERT_TRUE(follower.is_right()) << "seed " << seed << ", step " << step;
            ASSERT_LE(text.selection().end(), text.characters());
        }
    }
}

// The texts that Undo comes to, one after the other.
std::vector<std::string> undone(OwnText& text) {
    std::vector<std::string> texts;
    while (text.can_undo()) {
        text.undo();
        texts.push_back(text.all());
    }
    return texts;
}

void type_letters(OwnText& text, const std::string& letters) {
    for (const char letter : letters) {
        text.type(std::string(1, letter));
    }
}

TEST(OwnTextTest, AWordWithItsBlanksIsOneStep) {
    using Texts = std::vector<std::string>;
    OwnText text;
    type_letters(text, "one two  three\n  four");
    EXPECT_EQ(undone(text),
              (Texts{"one two  three\n  ", "one two  three", "one two  ", "one ", ""}));
    while (text.can_redo()) {
        text.redo();
    }
    EXPECT_EQ(text.all(), "one two  three\n  four");
    text.load("one two  three");
    text.select({14, 14});
    for (int i = 0; i < 9; ++i) {
        text.rub_out(text.selection().cursor - 1, text.selection().cursor);
    }
    EXPECT_EQ(text.all(), "one t");
    // "three", and then "two" as far as it went with the blanks behind it.
    EXPECT_EQ(undone(text), (Texts{"one two  ", "one two  three"}));
    EXPECT_EQ(text.selection().cursor, 14);
    text.select({0, 0});
    for (int i = 0; i < 6; ++i) {
        text.rub_out(0, 1);
    }
    EXPECT_EQ(undone(text), (Texts{"two  three", "one two  three"}));
}

TEST(OwnTextTest, AStepIsNotJoinedByWhatHasNothingToDoWithIt) {
    OwnText text;
    type_letters(text, "ab");
    text.part_steps(); // time went by
    type_letters(text, "cd");
    text.select({0, 0});
    text.select({4, 4});
    type_letters(text, "ef");
    text.mark_saved();
    EXPECT_FALSE(text.modified());
    type_letters(text, "gh");
    EXPECT_TRUE(text.modified());
    text.select({6, 8});
    text.type("i"); // in the place of what is selected
    type_letters(text, "j");
    EXPECT_EQ(text.all(), "abcdefij");
    text.undo();
    EXPECT_EQ(text.all(), "abcdefgh");
    EXPECT_EQ(text.selection(), (TextSelection{6, 8}));
    text.undo();
    EXPECT_EQ(text.all(), "abcdef");
    EXPECT_FALSE(text.modified());
    EXPECT_EQ(undone(text), (std::vector<std::string>{"abcd", "ab", ""}));
    EXPECT_TRUE(text.modified());
}

TEST(OwnTextTest, WhatWasUndoneGoesWhenSomethingElseIsWritten) {
    OwnText text;
    text.replace(0, 0, "one");
    text.undo();
    text.replace(0, 0, "two");
    EXPECT_FALSE(text.can_redo());
    EXPECT_EQ(text.history().states(), 2u); // nothing leads back to "one"
    text.undo();
    text.redo();
    EXPECT_EQ(text.all(), "two");
    text.mark_saved();
    text.undo();
    text.replace(0, 0, "two");
    EXPECT_TRUE(text.modified()); // the saved one is gone, and this is another
    for (int i = 0; i < 100; ++i) {
        text.replace(0, 0, "again and again");
        text.undo();
    }
    EXPECT_EQ(text.history().states(), 3u);
}

TEST(OwnTextTest, ItSaysWhenItHasChangedAndWhatIsSelected) {
    OwnText text;
    text.load("one two");
    int changed = 0;
    int selected = 0;
    const auto after = text.listen_after([&] { ++changed; });
    auto selection = text.listen_selection([&] { ++selected; });
    text.begin_step();
    text.replace(0, 1, "O");
    text.replace(4, 5, "T");
    text.select({3, 3});
    EXPECT_EQ(changed + selected, 0);
    text.end_step();
    EXPECT_EQ(changed, 1);
    EXPECT_EQ(selected, 1);
    text.select({3, 3});
    EXPECT_EQ(selected, 1);
    {
        const auto hush = text.hush();
        const auto inner = text.hush();
        text.select({0, 0});
        text.select({1, 2});
        EXPECT_EQ(selected, 1);
    }
    EXPECT_EQ(selected, 2);
    text.undo();
    EXPECT_EQ(changed, 2);
    EXPECT_EQ(selected, 3);
    selection.reset();
    text.select({2, 2});
    EXPECT_EQ(selected, 3);
}

TEST(OwnTextTest, AListenerMayGoAndComeWhileItIsTold) {
    OwnText text;
    int first = 0;
    int second = 0;
    std::unique_ptr<EditedText::Listener> own;
    std::unique_ptr<EditedText::Listener> late;
    own = text.listen([&](int, int, int) {
        ++first;
        text.replace(0, 0, "not from here");
        late = text.listen([&](int, int, int) { ++second; });
        own.reset();
    });
    text.replace(0, 0, "a");
    text.replace(0, 0, "b");
    EXPECT_EQ(text.all(), "ba");
    EXPECT_EQ(first, 1);
    EXPECT_GE(second, 1);
    // One that stays longer than the text.
    auto other = std::make_unique<OwnText>();
    const auto left = other->listen([](int, int, int) {});
    other.reset();
}

TEST(OwnTextTest, ALargeStepIsUndoneAtOnce) {
    std::string many;
    for (int i = 0; i < 100000; ++i) {
        many += "one word\n";
    }
    OwnText text;
    text.load(many);
    text.begin_step();
    for (int i = 0; i < 100000; ++i) {
        text.replace(i * 9, i * 9 + 3, "two");
    }
    text.end_step();
    EXPECT_EQ(text.piece(450000, 450009), "two word\n");
    text.undo();
    EXPECT_EQ(text.all(), many);
    EXPECT_FALSE(text.modified());
}

// The file was read again: one Undo brings the text from before back, and the older steps stay.
TEST(OwnTextTest, UndoGoesBehindATextThatWasReadAgain) {
    OwnText text;
    text.load("one\ntwo\n");
    const std::uint64_t opened = text.epoch();
    text.select({3, 3});
    text.type("x");
    EXPECT_TRUE(text.read_again(vermilion::TextState("one\ntwo\nthree\n")));
    const std::uint64_t read = text.epoch();
    EXPECT_NE(read, opened);
    EXPECT_EQ(text.selection().cursor, 0);
    text.undo();
    EXPECT_EQ(text.all(), "onex\ntwo\n");
    EXPECT_EQ(text.selection().cursor, 4);
    EXPECT_EQ(text.epoch(), opened);
    text.undo();
    EXPECT_EQ(text.all(), "one\ntwo\n");
    text.redo();
    text.redo();
    EXPECT_EQ(text.all(), "one\ntwo\nthree\n");
    EXPECT_EQ(text.epoch(), read);
    text.undo();
    text.type("y"); // a branch from the old text is of the old text's epoch
    EXPECT_EQ(text.epoch(), opened);
}

// A log that grows all day is one step, and no more states than two.
TEST(OwnTextTest, OneReadingAfterAnotherIsOneStep) {
    OwnText text;
    std::string log = "0\n";
    text.load(log);
    int told = 0;
    const auto ear = text.listen([&told](int, int removed, int added) { told += removed + added; });
    for (int i = 1; i < 500; ++i) {
        log += std::to_string(i) + "\n";
        text.read_again(text.state().remade(vermilion::TextState(log)));
    }
    EXPECT_EQ(text.all(), log);
    EXPECT_EQ(told, static_cast<int>(log.size()) - 2); // what is new, each time
    EXPECT_EQ(text.history().states(), 2u);
    EXPECT_FALSE(text.read_again(text.state().remade(vermilion::TextState(log)))); // nothing is new
    text.undo();
    EXPECT_EQ(text.all(), "0\n");
    text.redo();
    EXPECT_EQ(text.all(), log);
    text.replace(0, 0, "x"); // with an edit in between it is another step
    text.read_again(vermilion::TextState("new\n"));
    text.undo();
    EXPECT_EQ(text.all(), "x" + log);
}

// What was undone may lie behind the first reading: then a second does not take its place.
TEST(OwnTextTest, AReadingWithSomethingToRedoIsAStepOfItsOwn) {
    OwnText text;
    text.load("one");
    text.read_again(vermilion::TextState("two"));
    EXPECT_TRUE(text.history().joins_reading());
    const std::uint64_t second = text.epoch();
    text.replace(0, 0, "x");
    text.undo();
    EXPECT_FALSE(text.history().joins_reading());
    text.read_again(vermilion::TextState("three"));
    text.undo();
    EXPECT_EQ(text.all(), "two");
    EXPECT_EQ(text.epoch(), second);
}

// Another text in its place says nothing of a range, even where a part of it is the same: it grew
// over everything between the first difference and the last.
TEST(OwnTextTest, ARangeIsGoneWhenTheTextWasReadAgain) {
    OwnText text;
    text.load("time 1\nhead\nmine\ntail\ncount 1\n");
    vermilion::FollowedRange range(text, 12, 16);
    text.replace(0, 0, "x");
    EXPECT_FALSE(range.gone());
    EXPECT_EQ(text.piece(range.from(), range.to()), "mine");
    text.read_again(vermilion::TextState("time 2\nhead\nmine\ntail\ncount 2\n"));
    EXPECT_TRUE(range.gone());
    text.undo();
    EXPECT_TRUE(range.gone()); // for good: its places went with the other text
    const std::uint64_t before = text.exchanged();
    text.undo();
    text.redo();
    EXPECT_EQ(text.exchanged(), before); // steps of the same text
    text.redo();
    EXPECT_NE(text.exchanged(), before);
}

} // namespace
