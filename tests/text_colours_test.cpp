// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the colours of a text buffer: tags on the lines that were asked for, edits, schemes,
// what a character is, and, in a view on a real display, that what is seen is always right.

#include "ui/text_colours.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <random>
#include <string>
#include <vector>

#include "ui/code_view.h"
#include "ui/editor_scheme.h"
#include "ui/gtkx/object_ptr.h"
#include "ui/gtkx/string.h"
#include "ui/languages.h"

namespace {

using vermilion::ui::CodeView;
using vermilion::ui::editor_scheme;
using vermilion::ui::languages;
using vermilion::ui::TextColours;
using Buffer = vermilion::gtkx::ObjectPtr<GtkTextBuffer>;

constexpr char kCode[] = "/* one\n * two */\nint a = 12; // three\nchar *s = \"four %d\\n\";\n";

Buffer buffer_with(const std::string& text, const char* language) {
    Buffer buffer = Buffer::adopt(gtk_text_buffer_new(nullptr));
    gtk_text_buffer_set_text(buffer.get(), text.c_str(), static_cast<int>(text.size()));
    TextColours::of(buffer.get()).set_scheme(editor_scheme(false));
    TextColours::of(buffer.get())
        .set_language(language != nullptr ? languages().find(language) : nullptr);
    return buffer;
}

// Every stretch of a line with the colour, the weight and the background of its tags.
std::string look_of(GtkTextBuffer* buffer, int line) {
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_line(buffer, &at, line);
    std::string look;
    std::string before = "?";
    while (gtk_text_iter_ends_line(&at) == FALSE) {
        std::string here;
        GSList* tags = gtk_text_iter_get_tags(&at); // the list is ours
        for (GSList* node = tags; node != nullptr; node = node->next) {
            GdkRGBA* colour = nullptr;
            GdkRGBA* ground = nullptr;
            int weight = 0;
            g_object_get(node->data, "foreground-rgba", &colour, "background-rgba", &ground,
                         "weight", &weight, nullptr);
            for (GdkRGBA* one : {colour, ground}) {
                here += one != nullptr ? vermilion::gtkx::take_string(gdk_rgba_to_string(one)) + " "
                                       : "- ";
                gdk_rgba_free(one);
            }
            here += std::to_string(weight) + ";";
        }
        g_slist_free(tags);
        if (here != before) {
            look += std::to_string(gtk_text_iter_get_line_offset(&at)) + ":" + here + " ";
            before = here;
        }
        gtk_text_iter_forward_char(&at);
    }
    return look;
}

std::string text_of(GtkTextBuffer* buffer) {
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    return vermilion::gtkx::take_string(gtk_text_buffer_get_text(buffer, &start, &end, TRUE));
}

void expect_as_fresh(GtkTextBuffer* buffer, const char* language, int first, int last) {
    const Buffer fresh = buffer_with(text_of(buffer), language);
    TextColours::of(fresh.get()).finish(0, gtk_text_buffer_get_line_count(fresh.get()) - 1);
    for (int line = first; line <= last; ++line) {
        ASSERT_EQ(look_of(buffer, line), look_of(fresh.get(), line))
            << "line " << line + 1 << " of\n"
            << text_of(buffer);
    }
}

TEST(TextColoursTest, OnlyTheLinesThatWereAskedForHaveTags) {
    const Buffer buffer = buffer_with(kCode, "c");
    TextColours::of(buffer.get()).show(0, 1);
    EXPECT_NE(look_of(buffer.get(), 0), "0: ");
    EXPECT_EQ(look_of(buffer.get(), 2), "0: ");
    TextColours::of(buffer.get()).finish(0, 4);
    EXPECT_NE(look_of(buffer.get(), 2), "0: ");
}

// GTK 4.14 draws lines black that a tag covers from a line before them on (see paint_line()).
TEST(TextColoursTest, NoTagGoesOverALineBreak) {
    const Buffer buffer = buffer_with(kCode, "c");
    TextColours::of(buffer.get()).finish(0, 4);
    GtkTextIter at;
    gtk_text_buffer_get_start_iter(buffer.get(), &at);
    while (gtk_text_iter_forward_to_line_end(&at) != FALSE) {
        GSList* tags = gtk_text_iter_get_tags(&at);
        EXPECT_EQ(tags, nullptr) << gtk_text_iter_get_line(&at);
        g_slist_free(tags);
    }
}

TEST(TextColoursTest, PlainTextAndATextWithoutASchemeHaveNone) {
    const Buffer plain = buffer_with(kCode, nullptr);
    EXPECT_FALSE(TextColours::of(plain.get()).reads());
    TextColours::of(plain.get()).finish(0, 4);
    EXPECT_EQ(look_of(plain.get(), 0), "0: ");
    const Buffer bare = Buffer::adopt(gtk_text_buffer_new(nullptr));
    TextColours::of(bare.get()).set_language(languages().find("c"));
    gtk_text_buffer_set_text(bare.get(), "int a;", -1);
    TextColours::of(bare.get()).show(0, 0);
    EXPECT_EQ(look_of(bare.get(), 0), "0: ");
}

TEST(TextColoursTest, AnotherLanguageAndAnotherSchemeTakeTheOldTagsAway) {
    const Buffer buffer = buffer_with(kCode, "c");
    TextColours& colours = TextColours::of(buffer.get());
    colours.finish(0, 4);
    const std::string light = look_of(buffer.get(), 2);
    colours.set_scheme(editor_scheme(true));
    EXPECT_EQ(look_of(buffer.get(), 2), "0: ");
    colours.finish(0, 4);
    EXPECT_NE(look_of(buffer.get(), 2), light);
    colours.set_language(nullptr);
    for (int line = 0; line < 5; ++line) {
        EXPECT_EQ(gtk_text_tag_table_get_size(gtk_text_buffer_get_tag_table(buffer.get())), 0);
    }
}

TEST(TextColoursTest, WhatACharacterIs) {
    const Buffer buffer = buffer_with(kCode, "c");
    TextColours& colours = TextColours::of(buffer.get());
    ASSERT_TRUE(colours.read_to(4, 1000000));
    const auto at = [&](int line, int column) {
        GtkTextIter place;
        gtk_text_buffer_get_iter_at_line_offset(buffer.get(), &place, line, column);
        return static_cast<int>(colours.classes_at(place));
    };
    EXPECT_EQ(at(0, 3), vermilion::kClassComment);
    EXPECT_EQ(at(2, 0), vermilion::kClassNoSpellCheck);
    EXPECT_EQ(at(2, 15), vermilion::kClassComment);
    EXPECT_EQ(at(3, 12), vermilion::kClassString);
}

TEST(TextColoursTest, WhoListensHearsOfTheLanguageAndOfLinesThatAreSomethingElseNow) {
    const Buffer buffer = buffer_with(kCode, "c");
    TextColours& colours = TextColours::of(buffer.get());
    colours.finish(0, 4);
    int changed = 0;
    std::vector<std::pair<int, int>> lines;
    colours.listen([&] { ++changed; },
                   [&](int first, int last) { lines.emplace_back(first, last); });
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_line_offset(buffer.get(), &at, 1, 6);
    gtk_text_buffer_insert(buffer.get(), &at, "x", -1); // the comment goes on: "* twox */"
    colours.finish(0, 4);
    EXPECT_TRUE(lines.empty());
    gtk_text_buffer_get_iter_at_line_offset(buffer.get(), &at, 1, 8);
    GtkTextIter end = at;
    gtk_text_iter_forward_to_line_end(&end);
    gtk_text_buffer_delete(buffer.get(), &at, &end); // and now to the end of the text
    colours.finish(0, 4);
    EXPECT_EQ(lines, (std::vector<std::pair<int, int>>{{2, 5}}));
    colours.set_language(languages().find("cpp"));
    EXPECT_EQ(changed, 1);
}

// Random edits, many at once and one at a time, and Undo: after each, what was asked for looks as
// in a text that was never edited.
TEST(TextColoursTest, AfterEveryEditItLooksAsIfItHadBeenWrittenLikeThat) {
    const Buffer buffer = buffer_with(std::string(kCode) + kCode + kCode, "c");
    std::mt19937 random(12);
    const auto below = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
    const char* const pieces[] = {"/*", "*/", "\"", "//", "\n", "int ", "{", "#if 0\n", "x", "\\"};
    for (int round = 0; round < 300; ++round) {
        for (int edits = 1 + below(4); edits > 0; --edits) {
            const int size = gtk_text_buffer_get_char_count(buffer.get());
            GtkTextIter from;
            gtk_text_buffer_get_iter_at_offset(buffer.get(), &from, below(size + 1));
            switch (below(5)) {
            case 0: {
                GtkTextIter to = from;
                gtk_text_iter_forward_chars(&to, below(20));
                gtk_text_buffer_delete(buffer.get(), &from, &to);
                break;
            }
            case 1:
                gtk_text_buffer_undo(buffer.get());
                break;
            default:
                gtk_text_buffer_insert(buffer.get(), &from, pieces[below(10)], -1);
                break;
            }
        }
        const int last = gtk_text_buffer_get_line_count(buffer.get()) - 1;
        const int first = below(last + 1);
        const int end = std::min(first + 6, last);
        TextColours::of(buffer.get()).show(first, end);
        expect_as_fresh(buffer.get(), "c", first, end);
        if (HasFatalFailure()) {
            return;
        }
    }
}

// The same in a window, through the view itself: what is on the screen once it has come to rest.
class ColoursInViewTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!gtk_init_check()) {
            GTEST_SKIP() << "no display";
        }
        // A cursor that blinks never lets the main loop rest.
        g_object_set(gtk_settings_get_default(), "gtk-cursor-blink", FALSE, nullptr);
    }

    // Until no source of the main loop has had anything to do for a while.
    static void rest() {
        for (int quiet = 0; quiet < 30;) {
            quiet = g_main_context_iteration(nullptr, FALSE) != FALSE ? 0 : quiet + 1;
            g_usleep(500);
        }
    }
};

TEST_F(ColoursInViewTest, WhatIsInViewIsRightAfterEveryEdit) {
    const Buffer buffer = buffer_with(std::string(kCode) + kCode + kCode, "c");
    GtkWidget* window = gtk_window_new();
    GtkWidget* scrolled = gtk_scrolled_window_new();
    auto* view =
        GTK_WIDGET(g_object_new(vermilion_code_view_get_type(), "buffer", buffer.get(), nullptr));
    CodeView::of(view).set_line_numbers(true);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), view);
    gtk_window_set_child(GTK_WINDOW(window), scrolled);
    gtk_window_set_default_size(GTK_WINDOW(window), 500, 600);
    gtk_window_present(GTK_WINDOW(window));
    rest();
    std::mt19937 random(3);
    const auto below = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
    const char* const pieces[] = {"/*", "*/", "\"", "//", "\n", "int ", "{", "/* c{//\n"};
    for (int round = 0; round < 60; ++round) {
        for (int edits = 1 + below(5); edits > 0; --edits) {
            GtkTextIter at;
            gtk_text_buffer_get_iter_at_offset(
                buffer.get(), &at, below(gtk_text_buffer_get_char_count(buffer.get()) + 1));
            if (below(4) == 0) {
                gtk_text_buffer_undo(buffer.get());
            } else {
                gtk_text_buffer_insert(buffer.get(), &at, pieces[below(8)], -1);
            }
            for (int turns = below(12); turns > 0; --turns) {
                g_main_context_iteration(nullptr, FALSE);
                g_usleep(300);
            }
        }
        rest();
        GdkRectangle visible;
        gtk_text_view_get_visible_rect(GTK_TEXT_VIEW(view), &visible);
        GtkTextIter last;
        gtk_text_view_get_line_at_y(GTK_TEXT_VIEW(view), &last, visible.y + visible.height,
                                    nullptr);
        expect_as_fresh(buffer.get(), "c", 0, gtk_text_iter_get_line(&last));
        if (HasFatalFailure()) {
            break;
        }
    }
    gtk_window_destroy(GTK_WINDOW(window));
    rest();
}

} // namespace
