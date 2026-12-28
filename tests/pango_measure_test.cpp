// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests that lines measured by Pango and laid out by us stand as Pango's own layout has them.

#include "ui/pango_measure.h"

#include <gtest/gtest.h>
#include <pango/pangocairo.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <string>
#include <vector>

#include "gtkx/object_ptr.h"
#include "text/line_layout.h"

namespace {

using vermilion::LineLayout;
using vermilion::LineRoom;
using vermilion::MeasuredLine;
using vermilion::gtkx::ObjectPtr;
using vermilion::ui::pango_measure;

constexpr double kTab = 64;

ObjectPtr<PangoContext> context_with(const char* font) {
    auto context = ObjectPtr<PangoContext>::adopt(
        pango_font_map_create_context(pango_cairo_font_map_get_default()));
    PangoFontDescription* description = pango_font_description_from_string(font);
    pango_context_set_font_description(context.get(), description);
    pango_font_description_free(description);
    return context;
}

ObjectPtr<PangoLayout> layout_of(PangoContext* context, const std::string& text, int width) {
    auto layout = ObjectPtr<PangoLayout>::adopt(pango_layout_new(context));
    PangoTabArray* tabs = pango_tab_array_new(200, TRUE);
    for (int i = 0; i < 200; ++i) {
        pango_tab_array_set_tab(tabs, i, PANGO_TAB_LEFT, static_cast<int>(kTab) * (i + 1));
    }
    pango_layout_set_tabs(layout.get(), tabs);
    pango_tab_array_free(tabs);
    pango_layout_set_wrap(layout.get(), PANGO_WRAP_WORD_CHAR);
    pango_layout_set_width(layout.get(), width < 0 ? -1 : width * PANGO_SCALE);
    pango_layout_set_text(layout.get(), text.data(), static_cast<int>(text.size()));
    return layout;
}

// Without a soft hyphen: Pango draws a hyphen where it wraps there, and needs room for it.
// Words of many scripts, with what joins, what turns and what has no blanks between its words.
const std::vector<std::string> kWords = {
    "office", "value(size)", "a",      "x+=1;",  "Zażółć",   "e\u0301\u0302", "مرحبا",
    "العالم", "שלום",        "123",    "4.5",    "天地玄黄", "日本語。",      "👨‍👩‍👧",
    "😀",     "สวัสดีครับ",     "नमस्ते",   "한국어", "-",        "\"quoted\"",    "http://a.b/c?d=e",
    "(",      ")",           "\u200b", "\u00a0"};

std::string some_line(std::mt19937& random, int words) {
    std::string out;
    for (int i = 0; i < words; ++i) {
        out += kWords[random() % kWords.size()];
        const unsigned behind = random() % 12;
        out += behind == 0 ? "" : behind == 1 ? "\t" : behind == 2 ? "   " : " ";
    }
    return out;
}

bool turned(const MeasuredLine& line) {
    return std::any_of(line.letters.begin(), line.letters.end(),
                       [](const vermilion::Letter& letter) { return letter.level > 0; });
}

// Within letters that are drawn as one (ffi) the font may say where the cursor stands; we part
// them evenly, which is less than a pixel beside it.
TEST(PangoMeasureTest, EveryPlaceStandsWherePangoPutsIt) {
    for (const char* font : {"Monospace 11", "Sans 11", "Serif Italic 13"}) {
        const auto context = context_with(font);
        std::mt19937 random(7);
        for (int round = 0; round < 300; ++round) {
            const std::string text = some_line(random, static_cast<int>(random() % 12));
            const auto layout = layout_of(context.get(), text, -1);
            const MeasuredLine measured = pango_measure(context.get(), text, nullptr, true);
            const LineLayout ours(measured, LineRoom{0, kTab, false});
            // Pango turns a tab that stands between words to the left. By the rules of Unicode (L1)
            // it goes with the line, so that columns stay columns.
            if (text.find('\t') != std::string::npos && turned(measured)) {
                continue;
            }
            PangoLayoutLine* line = pango_layout_get_line_readonly(layout.get(), 0);
            int count = 0;
            const PangoLogAttr* places = pango_layout_get_log_attrs_readonly(layout.get(), &count);
            ASSERT_EQ(ours.characters() + 1, count);
            const char* at = text.c_str();
            // Where a line ends that begins at the right, Pango tells its other edge.
            const int ends = ours.right_to_left() ? count - 1 : count;
            for (int place = 0; place < ends; ++place, at = g_utf8_next_char(at)) {
                if (places[place].is_cursor_position != 0) {
                    int x = 0;
                    pango_layout_line_index_to_x(line, static_cast<int>(at - text.c_str()), FALSE,
                                                 &x);
                    EXPECT_NEAR(ours.x_of(place), x / static_cast<double>(PANGO_SCALE), 1)
                        << font << ", round " << round << ", place " << place << ": " << text;
                }
            }
        }
    }
}

TEST(PangoMeasureTest, RowsBeginWherePangoWraps) {
    const auto context = context_with("Sans 11");
    std::mt19937 random(11);
    int same = 0;
    int others = 0;
    int odd = 0; // where that does not explain it
    for (int round = 0; round < 500; ++round) {
        const std::string text = some_line(random, static_cast<int>(random() % 30));
        const int width = 60 + static_cast<int>(random() % 400);
        const auto layout = layout_of(context.get(), text, width);
        const LineLayout ours(pango_measure(context.get(), text, nullptr, true),
                              LineRoom{static_cast<double>(width), kTab, true});
        for (int row = 0; row < pango_layout_get_line_count(layout.get()); ++row) {
            const int start = pango_layout_line_get_start_index(
                pango_layout_get_line_readonly(layout.get(), row));
            const int place = static_cast<int>(g_utf8_strlen(text.data(), start));
            const int here = row < ours.rows() ? ours.row_start(row) : ours.characters();
            if (here == place) {
                ++same;
                continue;
            }
            // With us every blank hangs over the edge. Pango mostly takes a word to the next row
            // when the blank behind it has no room and is in another font.
            EXPECT_LT(place, here) << "round " << round << ", " << width << " wide: " << text;
            odd += ours.right(row - 1) - ours.left(row - 1) > width ? 0 : 1;
            ++others;
            break; // what follows begins elsewhere
        }
    }
    EXPECT_GT(same, 20 * others);
    EXPECT_GT(same, 100 * odd);
    RecordProperty("same", same);
    RecordProperty("others", others);
    RecordProperty("odd", odd);
}

// Lines of ordinary letters are not shaped: what comes out is the same.
TEST(PangoMeasureTest, OrdinaryLettersNeedNoShaping) {
    const std::vector<std::string> words = {"value(size)",
                                            "a",
                                            "x+=1;",
                                            "Za\u017c\u00f3\u0142\u0107",
                                            "\u041f\u0440\u0438\u0432\u0435\u0442",
                                            "office",
                                            "\u03b1\u03b2\u03b3",
                                            "-",
                                            "->",
                                            "\"q\"",
                                            "4.5",
                                            "http://a.b/c?d=e",
                                            "!=",
                                            "\u00ab\u00f8\u00bb"};
    for (const char* font : {"Monospace 11", "Monospace Bold 9"}) {
        const auto context = context_with(font);
        std::mt19937 random(5);
        for (int round = 0; round < 200; ++round) {
            std::string text;
            for (unsigned i = random() % 30; i > 0; --i) {
                text += words[random() % words.size()];
                text += random() % 8 == 0 ? "\t" : random() % 4 == 0 ? "" : " ";
            }
            const auto layout = layout_of(context.get(), text, -1);
            PangoAttrList* looks = pango_attr_list_new();
            PangoAttribute* bold = pango_attr_weight_new(PANGO_WEIGHT_BOLD);
            const long letters = g_utf8_strlen(text.c_str(), -1);
            const auto byte_of = [&text, letters](long place) {
                return static_cast<guint>(
                    g_utf8_offset_to_pointer(text.c_str(), std::min(place, letters)) -
                    text.c_str());
            };
            bold->start_index = byte_of(3);
            bold->end_index = byte_of(9);
            pango_attr_list_insert(looks, bold);
            pango_layout_set_attributes(layout.get(), looks);
            const MeasuredLine measured = pango_measure(context.get(), text, looks, true);
            pango_attr_list_unref(looks);
            const LineLayout ours(measured, LineRoom{0, kTab, false});
            int count = 0;
            const PangoLogAttr* places = pango_layout_get_log_attrs_readonly(layout.get(), &count);
            ASSERT_EQ(ours.characters() + 1, count);
            ASSERT_EQ(measured.letters.size() + 1, static_cast<std::size_t>(count));
            const char* at = text.c_str();
            for (int place = 0; place < count; ++place, at = g_utf8_next_char(at)) {
                int x = 0;
                pango_layout_line_index_to_x(pango_layout_get_line_readonly(layout.get(), 0),
                                             static_cast<int>(at - text.c_str()), FALSE, &x);
                ASSERT_NEAR(ours.x_of(place), x / static_cast<double>(PANGO_SCALE), 1)
                    << font << ": " << text << " at " << place;
                if (place > 0 && place + 1 < count) {
                    ASSERT_EQ(measured.letters[static_cast<std::size_t>(place)].may_wrap,
                              places[place].is_line_break != 0)
                        << text << " at " << place;
                }
            }
        }
    }
}

TEST(PangoMeasureTest, AnEnormousOrdinaryLineIsMeasuredAtOnce) {
    const auto context = context_with("Monospace 11");
    std::string text;
    while (text.size() < 1000000) {
        text += "a b c\u017c ";
    }
    pango_measure(context.get(), "warm up", nullptr, false);
    const auto begin = std::chrono::steady_clock::now();
    const MeasuredLine line = pango_measure(context.get(), text, nullptr, false);
    const std::chrono::duration<double, std::milli> time = std::chrono::steady_clock::now() - begin;
    EXPECT_GT(line.letters.size(), 800000U);
    RecordProperty("milliseconds", static_cast<int>(time.count()));
    EXPECT_LT(time.count(), 150);
}

// Pango's own layout takes seconds for some of these, and GTK's text with it.
TEST(PangoMeasureTest, TheTimeGrowsWithTheLineAndNoFaster) {
    const auto context = context_with("Monospace 11");
    for (const char* unit : {"if (value.size() > most) { return first; } ", "a\t", "a天bא",
                             "a\u0301", "مرحبا بالعالم 123 ", "x"}) {
        const auto time_of = [&](int count) {
            std::string text;
            while (static_cast<int>(text.size()) < count) {
                text += unit;
            }
            const auto begin = std::chrono::steady_clock::now();
            const LineLayout line(pango_measure(context.get(), text, nullptr, true),
                                  LineRoom{800, kTab, true});
            EXPECT_GT(line.rows(), 1);
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                             begin)
                .count();
        };
        time_of(1000);
        const double some = time_of(20000);
        EXPECT_LT(time_of(200000), 40 * some + 50) << unit;
    }
}

// The windows in which the places to wrap are looked for leave no trace.
TEST(PangoMeasureTest, ALongLineWrapsAsItsPartsDo) {
    const auto context = context_with("Monospace 11");
    std::mt19937 random(3);
    const std::string text = some_line(random, 4000);
    const MeasuredLine ours = pango_measure(context.get(), text, nullptr, true);
    const auto layout = layout_of(context.get(), text, -1);
    int count = 0;
    const PangoLogAttr* places = pango_layout_get_log_attrs_readonly(layout.get(), &count);
    ASSERT_GT(count, 12000);
    std::size_t next = 0;
    for (int place = 0; place + 1 < count; ++place) {
        if (places[place].is_cursor_position != 0) {
            ASSERT_EQ(ours.letters[next].at, place);
            ASSERT_EQ(ours.letters[next].may_wrap, place > 0 && places[place].is_line_break != 0)
                << place;
            ++next;
        }
    }
    EXPECT_EQ(next, ours.letters.size());
}

} // namespace
