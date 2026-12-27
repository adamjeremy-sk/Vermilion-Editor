// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of what a word is for Ctrl+Left, Ctrl+Right and a double click.

#include "ui/word_moves.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <string>

#include "marked_text.h"
#include "ui/gtkx/object_ptr.h"

namespace {

using namespace vermilion::ui;

// `text` with "|" at every place where Ctrl+Right (or Ctrl+Left, from the end) comes to rest.
std::string stops(const std::string& text, bool forward) {
    const auto buffer =
        vermilion::gtkx::ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
    gtk_text_buffer_set_text(buffer.get(), text.c_str(), -1);
    GtkTextIter at;
    if (forward) {
        gtk_text_buffer_get_start_iter(buffer.get(), &at);
    } else {
        gtk_text_buffer_get_end_iter(buffer.get(), &at);
    }
    std::string marked = text; // ASCII: offsets are bytes
    int before = -1;
    int shift = 0;
    for (;;) {
        forward ? forward_word_end(&at) : backward_word_start(&at);
        const int place = gtk_text_iter_get_offset(&at);
        if (place == before) {
            return marked;
        }
        before = place;
        marked.insert(static_cast<std::size_t>(place + shift), "|");
        shift += forward ? 1 : 0;
    }
}

std::string word_at(const std::string& text) {
    return vermilion::test::after(text, [](GtkTextBuffer* buffer) {
        GtkTextIter at;
        gtk_text_buffer_get_iter_at_mark(buffer, &at, gtk_text_buffer_get_insert(buffer));
        GtkTextIter start;
        GtkTextIter end;
        word_around(at, &start, &end);
        gtk_text_buffer_select_range(buffer, &end, &start);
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
