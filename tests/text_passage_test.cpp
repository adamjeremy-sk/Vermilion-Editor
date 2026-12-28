// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the passage that Compare with Clipboard keeps: a selection that follows the edits made
// in it, and the whole text without one (LB-41). No display is needed.

#include "flow/text_passage.h"
#include "own_text_util.h"

#include <gtest/gtest.h>

#include <memory>
#include <string>

namespace {

using vermilion::OwnText;
using vermilion::TextPassage;
using vermilion::test::set_all;

class TextPassageTest : public ::testing::Test {
protected:
    TextPassageTest() { document_->load("one\ntwo\nthree\n"); }

    void select(int from, int to) { document_->select({from, to}); }

    void insert(int at, const char* text) { document_->replace(at, at, text); }

    std::shared_ptr<OwnText> document_ = std::make_shared<OwnText>();
};

TEST_F(TextPassageTest, WithoutASelectionItIsTheWholeTextAsItIsNow) {
    TextPassage passage(document_);
    EXPECT_FALSE(passage.selection());
    insert(0, "zero\n");
    EXPECT_EQ(passage.text(), "zero\none\ntwo\nthree\n");
}

TEST_F(TextPassageTest, ASelectionStaysAfterItIsGoneAndTakesTheEdits) {
    select(4, 8);
    TextPassage passage(document_);
    EXPECT_TRUE(passage.selection());
    EXPECT_EQ(passage.text(), "two\n");
    select(0, 0);
    insert(5, "X");
    insert(0, "zero\n");
    EXPECT_EQ(passage.text(), "tXwo\n");
}

TEST_F(TextPassageTest, TextTypedAtEitherEndBelongsToIt) {
    select(4, 7);
    TextPassage passage(document_);
    insert(7, "!");
    insert(4, ">");
    EXPECT_EQ(passage.text(), ">two!");
}

// A reload from disk replaces the whole text: the passage is then all of it.
TEST_F(TextPassageTest, AReplacedTextIsThePassage) {
    select(4, 7);
    TextPassage passage(document_);
    set_all(*document_, "new\n");
    EXPECT_EQ(passage.text(), "new\n");
}

// The document may be closed while its passage is still compared.
TEST_F(TextPassageTest, ItKeepsTheText) {
    select(4, 7);
    const TextPassage passage(document_);
    const std::weak_ptr<OwnText> text = document_;
    document_.reset();
    EXPECT_FALSE(text.expired());
    EXPECT_EQ(passage.text(), "two");
}

} // namespace
