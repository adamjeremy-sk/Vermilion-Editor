// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the bracket at the cursor and the one that belongs to it.

#include "ui/bracket_match.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <string>

#include "marked_text.h"
#include "ui/editor_scheme.h"
#include "ui/gtkx/object_ptr.h"
#include "ui/languages.h"
#include "ui/text_colours.h"

namespace {

using namespace vermilion::ui;
using Buffer = vermilion::gtkx::ObjectPtr<GtkTextBuffer>;

Buffer buffer_with(const std::string& marked, const char* language) {
    Buffer buffer = Buffer::adopt(gtk_text_buffer_new(nullptr));
    vermilion::test::put_marked(buffer.get(), marked);
    TextColours& colours = TextColours::of(buffer.get());
    colours.set_scheme(editor_scheme(false));
    colours.set_language(language != nullptr ? languages().find(language) : nullptr);
    colours.finish(0, gtk_text_buffer_get_line_count(buffer.get()) - 1);
    return buffer;
}

// The offsets of the two, "3 9"; empty for none.
std::string pair_at(const std::string& marked, const char* language = nullptr) {
    const Buffer buffer = buffer_with(marked, language);
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(buffer.get(), &at, gtk_text_buffer_get_insert(buffer.get()));
    GtkTextIter bracket;
    GtkTextIter other;
    if (!find_bracket_pair(buffer.get(), at, &bracket, &other)) {
        return "";
    }
    return std::to_string(gtk_text_iter_get_offset(&bracket)) + " " +
           std::to_string(gtk_text_iter_get_offset(&other));
}

TEST(BracketMatchTest, TheOneBehindTheCursorCountsBeforeTheOneBeforeIt) {
    EXPECT_EQ(pair_at("|(a)"), "0 2");
    EXPECT_EQ(pair_at("(|a)"), "0 2");
    EXPECT_EQ(pair_at("(a)|"), "2 0");
    EXPECT_EQ(pair_at("(a)|[b]"), "3 5");
    EXPECT_EQ(pair_at("(a|a)"), "");
    EXPECT_EQ(pair_at("(a\n|b)"), "");
}

TEST(BracketMatchTest, PairsInsideAreLeftOut) {
    EXPECT_EQ(pair_at("|{ {} [}] }"), "0 6");
    EXPECT_EQ(pair_at("|(()\n())"), "0 6");
    EXPECT_EQ(pair_at("|(()"), "");
}

TEST(BracketMatchTest, ACommentAndAStringKeepTheirOwn) {
    EXPECT_EQ(pair_at("|( /* ) */ )", "c"), "0 10");
    EXPECT_EQ(pair_at("( /* |( */ )", "c"), "");
    EXPECT_EQ(pair_at("f|(\")\")", "c"), "1 5");
}

TEST(BracketMatchTest, TheSearchHasItsLimit) {
    const std::string near(static_cast<std::size_t>(kBracketReach) - 1, ' ');
    EXPECT_NE(pair_at("|(" + near + ")"), "");
    EXPECT_EQ(pair_at("|(" + near + " )"), "");
}

TEST(BracketMatchTest, ThePairIsShadedWhileTheShadeIsOn) {
    const Buffer buffer = buffer_with("|(a)", nullptr);
    BracketShade shade(buffer.get());
    const auto shaded = [&buffer] {
        std::string places;
        GtkTextIter at;
        gtk_text_buffer_get_start_iter(buffer.get(), &at);
        for (int i = 0; gtk_text_iter_is_end(&at) == FALSE; ++i) {
            GSList* tags = gtk_text_iter_get_tags(&at); // the list is ours
            places += tags != nullptr ? std::to_string(i) : "";
            g_slist_free(tags);
            gtk_text_iter_forward_char(&at);
        }
        return places;
    };
    const auto rest = [] {
        const gint64 end = g_get_monotonic_time() + 3 * 1000 * BracketShade::kRestMs;
        while (g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
            g_usleep(1000);
        }
    };
    EXPECT_EQ(shaded(), "");
    shade.set_on(true);
    EXPECT_EQ(shaded(), "02");
    GtkTextIter at;
    gtk_text_buffer_get_end_iter(buffer.get(), &at);
    gtk_text_buffer_insert(buffer.get(), &at, " x", -1);
    gtk_text_buffer_place_cursor(buffer.get(), &at);
    rest();
    EXPECT_EQ(shaded(), "");
    gtk_text_buffer_get_start_iter(buffer.get(), &at);
    gtk_text_buffer_place_cursor(buffer.get(), &at);
    rest();
    EXPECT_EQ(shaded(), "02");
    shade.set_on(false);
    EXPECT_EQ(shaded(), "");
}

} // namespace
