// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of what a word is for Ctrl+Left, Ctrl+Right and a double click.

#include "flow/word_moves.h"

#include <gtest/gtest.h>

#include <string>

#include "marked_text.h"
#include "ui/pango_words.h"

namespace {

using namespace vermilion;

// `text` with "|" at every place where Ctrl+Right (or Ctrl+Left, from the end) comes to rest.
std::string stops(const std::string& text, bool forward) {
    PlainText plain(text);
    TextWords words(plain, vermilion::ui::pango_word_breaks);
    int at = forward ? 0 : plain.characters();
    std::string marked = text; // ASCII: offsets are bytes
    int before = -1;
    int shift = 0;
    for (;;) {
        forward ? forward_word_end(words, &at) : backward_word_start(words, &at);
        const int place = at;
        if (place == before) {
            return marked;
        }
        before = place;
        marked.insert(static_cast<std::size_t>(place + shift), "|");
        shift += forward ? 1 : 0;
    }
}

std::string word_at(const std::string& marked) {
    return vermilion::test::after(marked, [](EditedText& text) {
        TextWords words(text, vermilion::ui::pango_word_breaks);
        const vermilion::PlaceRange word = word_around(words, text.selection().cursor);
        text.select({word.from, word.to});
    });
}

TEST(WordMovesTest, NamesAndOtherSignsAreWordsOfTheirOwn) {
    EXPECT_EQ(stops("one_two = three;", true), "one_two| =| three|;|");
    EXPECT_EQ(stops("one_two = three;", false), "|one_two |= |three|;");
    EXPECT_EQ(stops("a->b(c);", true), "a|->|b|(|c|);|");
    EXPECT_EQ(stops("__init__ x", true), "__init__| x|");
}

TEST(WordMovesTest, ADoubleClickTakesTheWordOrTheBlanks) {
    EXPECT_EQ(word_at("one t|wo_three four"), "one ^two_three| four");
    EXPECT_EQ(word_at("a = |= b"), "a = ^=| b");
    EXPECT_EQ(word_at("one  |  two"), "one^    |two");
    EXPECT_EQ(word_at("one\n  |  two"), "one\n^    |two");
}

} // namespace
