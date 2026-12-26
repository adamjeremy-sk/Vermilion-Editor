// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of counting words and of the words that finish another.

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "core/count_text.h"
#include "core/text_words.h"

namespace {

using vermilion::TextCount;
using vermilion::WordCounter;
using vermilion::words_beginning;
using vermilion::words_of;
using vermilion::WordsOfText;
using Words = std::vector<std::string>;

TextCount counted(const std::string& text) {
    WordCounter counter;
    counter.add(text);
    return counter.count();
}

TEST(WordCounter, WordsStandBetweenBlanksAsForWc) {
    EXPECT_EQ(counted(""), (TextCount{0, 0, 0}));
    EXPECT_EQ(counted("one"), (TextCount{1, 3, 1}));
    EXPECT_EQ(counted("one two\n"), (TextCount{2, 8, 1}));
    EXPECT_EQ(counted("\n\n"), (TextCount{0, 2, 2}));
    EXPECT_EQ(counted("  don't stop-gap\tx=1;\u00a0(a) -\n b"), (TextCount{6, 30, 2}));
    EXPECT_EQ(counted("na\u00efve \u0442\u0435\u043a\u0441\u0442 \ud55c\uad6d\uc5b4"),
              (TextCount{3, 15, 1}));
}

TEST(WordCounter, ChineseAndJapaneseCountByTheCharacter) {
    EXPECT_EQ(counted("\u4f60\u597d\uff0c\u4e16\u754c\u3002").words, 4u); // two signs between
    EXPECT_EQ(counted("\u3053\u308c\u306fvim\u3067\u3059").words, 6u);
    EXPECT_EQ(counted("vim\u3002 emacs").words, 2u);
    EXPECT_EQ(counted("\u4e16\u754c!").words, 2u);
}

TEST(WordCounter, ThePiecesOfATextMakeNoDifference) {
    const std::string text = "one two\nthree \u4f60\u597d four";
    WordCounter counter;
    for (const char* piece : {"on", "e t", "wo", "\nth", "ree ", "\u4f60", "\u597d", " fou", "r"}) {
        counter.add(piece);
    }
    EXPECT_EQ(counter.count(), counted(text));
}

Words plain(const WordsOfText& list) {
    Words words;
    for (const auto& one : list) {
        words.push_back(one.word);
    }
    return words;
}

TEST(WordsOf, TheyAreLettersDigitsAndUnderscoresSortedByTheirSmallLetters) {
    const WordsOfText list =
        words_of("int Main_loop(x2y, 3abc) { Main_loop; } it's \u00fcber u\u0308ber Int", nullptr);
    EXPECT_EQ(plain(list), (Words{"Int", "int", "Main_loop", "u\u0308ber", "x2y", "\u00fcber"}));
    EXPECT_TRUE(words_of(std::string(200, 'x') + " ab", nullptr).empty()); // data, and too short
}

TEST(WordsBeginning, ThoseWithTheSameCapitalsComeFirst) {
    const WordsOfText one = words_of("return Result ret other", nullptr);
    const WordsOfText two = words_of("RETRY return rest_of", nullptr);
    EXPECT_EQ(words_beginning({&one, &two}, "re", 10),
              (Words{"rest_of", "ret", "return", "Result", "RETRY"}));
    EXPECT_EQ(words_beginning({&one, &two}, "ret", 10), (Words{"return", "RETRY"}));
    EXPECT_EQ(words_beginning({&one, &two}, "re", 2), (Words{"rest_of", "ret"}));
    EXPECT_EQ(words_beginning({&one, &two}, "Re", 2), (Words{"Result", "rest_of"}));
    EXPECT_TRUE(words_beginning({&one}, "zz", 10).empty());
}

TEST(CountText, TheTextsOfTheStatusBar) {
    EXPECT_EQ(vermilion::words_text(1), "1 word");
    EXPECT_EQ(vermilion::words_text(1204), "1,204 words");
    EXPECT_EQ(vermilion::selected_words_text(35, 1204), "35 of 1,204 words");
    EXPECT_EQ(vermilion::counts_text(TextCount{3, 7310, 1}), "7,310 characters, 1 line");
}

} // namespace
