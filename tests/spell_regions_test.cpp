// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the parts of a text whose spelling is checked: the same as character by character,
// wherever a piece begins and ends, and quick in an enormous line.

#include "ui/spell_regions.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <random>
#include <string>
#include <vector>

#include "ui/gtkx/object_ptr.h"
#include "ui/languages.h"
#include "ui/text_colours.h"

namespace {

using namespace vermilion::ui;
using Buffer = vermilion::gtkx::ObjectPtr<GtkTextBuffer>;

Buffer buffer_with(const std::string& text, const char* language) {
    Buffer buffer = Buffer::adopt(gtk_text_buffer_new(nullptr));
    gtk_text_buffer_set_text(buffer.get(), text.c_str(), static_cast<int>(text.size()));
    TextColours& colours = TextColours::of(buffer.get());
    colours.set_language(languages().find(language));
    colours.finish(0, gtk_text_buffer_get_line_count(buffer.get()) - 1);
    return buffer;
}

TEST(SpellRegionsTest, AnyPieceHasWhatIsCheckedCharacterByCharacter) {
    std::string text;
    for (int i = 0; i < 20; ++i) {
        text += "int é = f(\"ünd %d\", 'x'); // größe\n/* zwei\n\nZeilen */ return; \"\n";
    }
    const Buffer buffer = buffer_with(text, "c");
    TextColours& colours = TextColours::of(buffer.get());
    const int size = gtk_text_buffer_get_char_count(buffer.get());
    std::mt19937 random(5);
    for (int round = 0; round < 500; ++round) {
        int from = static_cast<int>(random() % static_cast<unsigned>(size + 1));
        int to = static_cast<int>(random() % static_cast<unsigned>(size + 1));
        if (from > to) {
            std::swap(from, to);
        }
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_iter_at_offset(buffer.get(), &start, from);
        gtk_text_buffer_get_iter_at_offset(buffer.get(), &end, to);
        std::string wanted;
        for (GtkTextIter at = start; gtk_text_iter_compare(&at, &end) < 0;
             gtk_text_iter_forward_char(&at)) {
            wanted += (colours.classes_at(at) & vermilion::kClassNoSpellCheck) != 0 ? '-' : 'x';
        }
        std::string is(wanted.size(), '-');
        for (const vermilion::CharRange& range : checked_regions(buffer.get(), start, end)) {
            ASSERT_LE(range.end, is.size());
            is.replace(range.begin, range.end - range.begin, range.end - range.begin, 'x');
        }
        ASSERT_EQ(is, wanted) << from << " to " << to;
    }
}

TEST(SpellRegionsTest, APieceOfAnEnormousLineCostsNoMoreThanAnother) {
    std::string line = "[";
    for (int i = 0; i < 20000; ++i) {
        line += "{\"name\": \"a word\", \"n\": 12},";
    }
    const Buffer buffer = buffer_with(line, "json");
    TextColours::of(buffer.get()).classes_of(0);
    const gint64 before = g_get_monotonic_time();
    for (int from = 0; from < 400000; from += 40000) {
        GtkTextIter start;
        GtkTextIter end;
        gtk_text_buffer_get_iter_at_offset(buffer.get(), &start, from);
        gtk_text_buffer_get_iter_at_offset(buffer.get(), &end, from + 8192);
        // Behind the place where the reading of the line stops for good there may be none.
        const bool any = !checked_regions(buffer.get(), start, end).empty();
        EXPECT_TRUE(any || from > 0) << from;
    }
    EXPECT_LT(g_get_monotonic_time() - before, 5 * G_USEC_PER_SEC); // it was a minute
}

} // namespace
