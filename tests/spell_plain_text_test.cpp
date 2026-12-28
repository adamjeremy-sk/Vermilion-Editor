// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Spell checking of a text that is not GTK's, in a view that is not GTK's either: it needs no more
// than text/edited_text.h and flow/spell_view.h ask.

#include <glib.h>
#include <gtest/gtest.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "flow/spell_adapter.h"
#include "plain_text.h"

namespace {

using vermilion::CharRange;
using vermilion::PlaceRange;
using vermilion::SpellAdapter;
using vermilion::TextRanges;
using Words = std::vector<std::string>;

// What the tests see and say of the view that the adapter owns.
struct Seen {
    PlaceRange in_view{0, 0};
    const TextRanges* underlined = nullptr;
    int unread = 0; // how often reading on is not enough
    Words read;     // the pieces that were asked for, by their first ten characters
    std::function<void()> language;
    std::function<void(int, int)> reread;
};

// All of the text is prose, but for the lines that begin with '#'.
class PlainView : public vermilion::SpellView {
public:
    PlainView(const PlainText& text, Seen& seen) : text_(text), seen_(seen) {}

    PlaceRange in_view() const override { return seen_.in_view; }
    bool read_to(int, std::int64_t) override { return seen_.unread-- <= 0; }
    std::vector<CharRange> checked_regions(int from, int to) override {
        const std::string piece = text_.piece(from, to);
        seen_.read.push_back(piece.substr(0, 10));
        std::vector<CharRange> regions;
        for (std::size_t at = 0; at < piece.size();) {
            const std::size_t end = std::min(piece.find('\n', at), piece.size());
            if (piece[at] != '#') {
                regions.push_back({at, end});
            }
            at = end + 1;
        }
        return regions;
    }
    vermilion::SpellRules rules() const override { return vermilion::SpellRules::Text; }
    void underline(const TextRanges* misspelt) override { seen_.underlined = misspelt; }
    void draw() override {}
    void listen(std::function<void()> language, std::function<void(int, int)> reread) override {
        seen_.language = std::move(language);
        seen_.reread = std::move(reread);
    }

private:
    const PlainText& text_;
    Seen& seen_;
};

class SpellPlainTextTest : public ::testing::Test {
protected:
    void check(std::string text) {
        vermilion::SpellOptions options;
        options.check = true;
        checker_.set_options(options);
        text_ = std::make_shared<PlainText>(std::move(text));
        adapter_ = std::make_unique<SpellAdapter>(text_, std::make_unique<PlainView>(*text_, seen_),
                                                  checker_, nullptr);
    }

    bool settle() {
        const gint64 end = g_get_monotonic_time() + 20 * G_USEC_PER_SEC;
        while (!adapter_->settled() && g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
        }
        return adapter_->settled();
    }

    Words marked() const {
        Words words;
        for (auto word = seen_.underlined->ending_after(0); word.has_value();
             word = seen_.underlined->ending_after(word->to)) {
            words.push_back(text_->piece(word->from, word->to));
        }
        return words;
    }

    Seen seen_;
    vermilion::SpellChecker checker_{"/nonexistent/words.txt", {"en_US", "en"}};
    std::shared_ptr<PlainText> text_;
    std::unique_ptr<SpellAdapter> adapter_;
};

TEST_F(SpellPlainTextTest, MarksStayOnTheirWordsWhileTheTextChanges) {
    check("one wrold\n# teh code\nand fiels\n");
    ASSERT_TRUE(settle());
    EXPECT_EQ(marked(), (Words{"wrold", "fiels"}));
    text_->replace(0, 0, "two ");
    text_->replace(14, 25, "");
    EXPECT_EQ(marked(), (Words{"wrold", "fiels"})); // before anything is checked again
    EXPECT_FALSE(adapter_->settled());
    text_->replace(4, 7, "teh");
    ASSERT_TRUE(settle());
    EXPECT_EQ(marked(), (Words{"teh", "wrold", "fiels"}));
}

TEST_F(SpellPlainTextTest, OnlyTheLinesOfAnEditAreCheckedAgain) {
    check("one line\ntwo line\nthe wrold\nend\n");
    ASSERT_TRUE(settle());
    seen_.read.clear();
    text_->replace(9, 12, "teh");
    ASSERT_TRUE(settle());
    EXPECT_EQ(seen_.read, Words{"teh line\n"});
    EXPECT_EQ(marked(), (Words{"teh", "wrold"}));
}

TEST_F(SpellPlainTextTest, ThePieceInViewComesFirstAndReadingOnIsWaitedFor) {
    std::string text;
    while (text.size() < 60000) {
        text += "all of these words are right\n";
    }
    text += "wrold here\n";
    seen_.in_view = {static_cast<int>(text.size()) - 11, static_cast<int>(text.size())};
    seen_.unread = 3;
    check(text);
    ASSERT_TRUE(settle());
    ASSERT_GT(seen_.read.size(), 2u);
    EXPECT_EQ(seen_.read[0], "wrold here");
    EXPECT_EQ(marked(), Words{"wrold"});
}

TEST_F(SpellPlainTextTest, LinesThatWereReadAgainAreCheckedAgain) {
    check("one\n#teh\ntwo\n");
    ASSERT_TRUE(settle());
    seen_.read.clear();
    seen_.reread(1, 2);
    ASSERT_TRUE(settle());
    EXPECT_EQ(seen_.read, Words{"#teh\n"});
}

TEST_F(SpellPlainTextTest, AWordIsForgottenHoweverManyThereAre) {
    std::string text;
    for (int i = 0; i < 4000; ++i) {
        text += "wrold teh Wrold\n";
    }
    check(text);
    ASSERT_TRUE(settle());
    EXPECT_EQ(seen_.underlined->size(), 12000u);
    checker_.ignore_all("wrold");
    EXPECT_EQ(marked(), Words(4000, "teh"));
}

TEST_F(SpellPlainTextTest, NothingIsUnderlinedOrToldAfterwards) {
    check("one wrold\n");
    adapter_.reset();
    EXPECT_EQ(seen_.underlined, nullptr);
    EXPECT_FALSE(seen_.language || seen_.reread);
    text_->replace(0, 3, "");
}

} // namespace
