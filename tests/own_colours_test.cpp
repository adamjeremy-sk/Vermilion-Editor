// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the colours of our own text: as those of a GtkTextBuffer, and right through any edits in
// what a layout has kept.

#include "ui/own_colours.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "gtkx/object_ptr.h"
#include "text/text_layout.h"
#include "ui/editor_scheme.h"
#include "ui/languages.h"
#include "ui/text_colours.h"

namespace {

using vermilion::Letter;
using vermilion::LineRoom;
using vermilion::MeasuredLine;
using vermilion::OwnText;
using vermilion::TextLayout;
using vermilion::ui::editor_scheme;
using vermilion::ui::languages;
using vermilion::ui::OwnColours;
using vermilion::ui::OwnViewMark;
using vermilion::ui::TextColours;

constexpr char kCode[] = "/* one\n * two */\nint a = 12; // three\nchar *s = \"four %d\\n\";\n";

std::string named(const GdkRGBA& colour) {
    char text[24];
    g_snprintf(text, sizeof text, "%02x%02x%02x", static_cast<int>(colour.red * 255 + 0.5),
               static_cast<int>(colour.green * 255 + 0.5),
               static_cast<int>(colour.blue * 255 + 0.5));
    return text;
}

// The look of each character of a line: its colour, the one behind it, bold, italic, size.
std::vector<std::string> looks_of(OwnColours& colours, OwnText& text, int line) {
    const std::string bytes = text.piece(text.line_start(line), text.line_start(line + 1));
    std::vector<OwnViewMark> marks;
    colours.marks(line, marks);
    PangoAttrList* list = colours.letters(line);
    std::vector<std::string> out;
    const char* const end = bytes.data() + bytes.size();
    for (const char* at = bytes.data(); at < end && *at != '\n'; at = g_utf8_next_char(at)) {
        const auto place = static_cast<int>(out.size());
        const auto byte = static_cast<guint>(at - bytes.data());
        std::string look;
        GSList* all = list != nullptr ? pango_attr_list_get_attributes(list) : nullptr;
        std::vector<std::string> parts(4, "-");
        for (GSList* i = all; i != nullptr; i = i->next) {
            auto* one = static_cast<PangoAttribute*>(i->data);
            if (byte >= one->start_index && byte < one->end_index) {
                if (const PangoAttrColor* colour = pango_attribute_as_color(one)) {
                    const GdkRGBA rgba{static_cast<float>(colour->color.red / 65535.0),
                                       static_cast<float>(colour->color.green / 65535.0),
                                       static_cast<float>(colour->color.blue / 65535.0), 1};
                    parts[0] = named(rgba);
                } else if (one->klass->type == PANGO_ATTR_WEIGHT) {
                    parts[1] = std::to_string(pango_attribute_as_int(one)->value);
                } else if (one->klass->type == PANGO_ATTR_STYLE) {
                    parts[2] = std::to_string(pango_attribute_as_int(one)->value);
                } else if (one->klass->type == PANGO_ATTR_SCALE) {
                    parts[3] = std::to_string(pango_attribute_as_float(one)->value);
                }
            }
        }
        g_slist_free_full(
            all, [](gpointer one) { pango_attribute_destroy(static_cast<PangoAttribute*>(one)); });
        for (const std::string& part : parts) {
            look += part + " ";
        }
        for (const OwnViewMark& mark : marks) {
            look += place >= mark.from && place < mark.to ? "on " + named(mark.colour) : "";
        }
        out.push_back(look);
    }
    g_clear_pointer(&list, pango_attr_list_unref);
    return out;
}

// The same of a GtkTextBuffer's tags.
std::vector<std::string> looks_of(GtkTextBuffer* buffer, int line) {
    std::vector<std::string> out;
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_line(buffer, &at, line);
    for (; gtk_text_iter_ends_line(&at) == FALSE; gtk_text_iter_forward_char(&at)) {
        std::vector<std::string> parts(4, "-");
        std::string behind;
        GSList* tags = gtk_text_iter_get_tags(&at);
        for (GSList* i = tags; i != nullptr; i = i->next) {
            GdkRGBA* colour = nullptr;
            GdkRGBA* ground = nullptr;
            int weight = 0;
            PangoStyle style = PANGO_STYLE_NORMAL;
            double scale = 1;
            gboolean weighs = FALSE;
            gboolean styled = FALSE;
            gboolean scaled = FALSE;
            g_object_get(i->data, "foreground-rgba", &colour, "background-rgba", &ground, "weight",
                         &weight, "weight-set", &weighs, "style", &style, "style-set", &styled,
                         "scale", &scale, "scale-set", &scaled, nullptr);
            parts[0] = colour != nullptr ? named(*colour) : "-";
            parts[1] = weighs != FALSE ? std::to_string(weight) : "-";
            parts[2] = styled != FALSE ? std::to_string(static_cast<int>(style)) : "-";
            parts[3] = scaled != FALSE ? std::to_string(scale) : "-";
            behind = ground != nullptr ? "on " + named(*ground) : "";
            g_clear_pointer(&colour, gdk_rgba_free);
            g_clear_pointer(&ground, gdk_rgba_free);
        }
        g_slist_free(tags);
        std::string look;
        for (const std::string& part : parts) {
            look += part + " ";
        }
        out.push_back(look + behind);
    }
    return out;
}

TEST(OwnColoursTest, EverySampleLooksAsInAGtkTextBuffer) {
    int lines = 0;
    for (const auto& entry : std::filesystem::directory_iterator(SAMPLES)) {
        const vermilion::LanguageInfo* language =
            vermilion::ui::language_of_file(entry.path().string());
        if (language == nullptr || !entry.is_regular_file()) {
            continue;
        }
        SCOPED_TRACE(entry.path().filename().string());
        std::ifstream file(entry.path());
        const std::string bytes((std::istreambuf_iterator<char>(file)),
                                std::istreambuf_iterator<char>());
        if (g_utf8_validate(bytes.data(), static_cast<gssize>(bytes.size()), nullptr) == FALSE ||
            bytes.find('\r') != std::string::npos) {
            continue;
        }
        for (const bool dark : {false, true}) {
            const auto buffer =
                vermilion::gtkx::ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
            gtk_text_buffer_set_text(buffer.get(), bytes.data(), static_cast<int>(bytes.size()));
            TextColours& theirs = TextColours::of(buffer.get());
            theirs.set_scheme(editor_scheme(dark));
            theirs.set_language(language);
            const int count = gtk_text_buffer_get_line_count(buffer.get());
            theirs.finish(0, count - 1);
            OwnText text;
            text.load(bytes);
            OwnColours ours(text, [](int, int) {});
            ours.set_scheme(editor_scheme(dark));
            ours.set_language(language);
            ours.finish();
            for (int line = 0; line < count; ++line) {
                ASSERT_EQ(looks_of(ours, text, line), looks_of(buffer.get(), line)) << line + 1;
                ++lines;
            }
        }
    }
    EXPECT_GT(lines, 700);
}

// A layout whose letters are as wide as their look says: so it tells which looks it has kept.
MeasuredLine measured_by_look(std::string_view line, const std::vector<std::string>& looks) {
    MeasuredLine out;
    out.characters = static_cast<int>(looks.size());
    for (std::size_t i = 0; i < looks.size(); ++i) {
        Letter letter;
        letter.at = static_cast<int>(i);
        letter.width = static_cast<float>(1 + std::hash<std::string>()(looks[i]) % 1000);
        out.letters.push_back(letter);
    }
    EXPECT_LE(out.letters.size(), line.size());
    return out;
}

TEST(OwnColoursTest, WhatIsLaidOutHasTheRightLooksThroughAnyEdits) {
    const char* const pieces[] = {"/*", "*/", "\"", "//", "\n", "int ", "{", "#if 0\n", "x", "ä"};
    for (unsigned seed = 0; seed < 12; ++seed) {
        std::mt19937 random(seed);
        const auto below = [&](int n) {
            return static_cast<int>(random() % static_cast<unsigned>(n));
        };
        OwnText text;
        text.load(std::string(kCode) + kCode + kCode + kCode);
        TextLayout* kept = nullptr;
        OwnColours colours(text, [&kept](int first, int last) {
            if (kept != nullptr) {
                kept->measure_again(first, last);
            }
        });
        colours.set_scheme(editor_scheme(false));
        colours.set_language(languages().find("c"));
        TextLayout layout(text, LineRoom{0, 40, false}, [&](std::string_view line, int number) {
            return measured_by_look(line, number < 0 ? std::vector<std::string>(line.size())
                                                     : looks_of(colours, text, number));
        });
        kept = &layout;
        for (int round = 0; round < 60; ++round) {
            SCOPED_TRACE("seed " + std::to_string(seed) + ", round " + std::to_string(round));
            for (int edits = 1 + below(3); edits > 0; --edits) {
                const int from = below(text.characters() + 1);
                switch (below(5)) {
                case 0:
                    text.replace(from, std::min(from + below(20), text.characters()), "");
                    break;
                case 1:
                    text.undo();
                    break;
                default:
                    text.replace(from, from, pieces[below(10)]);
                }
            }
            colours.prepare(0, layout.lines());
            OwnText other;
            other.load(text.all());
            OwnColours fresh(other, [](int, int) {});
            fresh.set_scheme(editor_scheme(false));
            fresh.set_language(languages().find("c"));
            fresh.finish();
            for (int line = 0; line < layout.lines(); ++line) {
                double width = 0;
                for (const std::string& look : looks_of(fresh, other, line)) {
                    width += 1 + static_cast<double>(std::hash<std::string>()(look) % 1000);
                }
                ASSERT_EQ(layout.line(line)->right(0), width) << "line " << line + 1;
            }
        }
    }
}

// What cannot be read at once is plain, and asked for again when it is known.
TEST(OwnColoursTest, ALineFarDownIsPlainUntilItIsRead) {
    std::string code;
    while (code.size() < 3000000) {
        code += kCode;
    }
    OwnText text;
    text.load(code);
    std::vector<int> again;
    OwnColours colours(text, [&again](int first, int last) { again = {first, last}; });
    colours.set_scheme(editor_scheme(false));
    colours.set_language(languages().find("c"));
    again.clear();
    const int last = text.line_of(text.characters()) - 2; // int a = 12; // three
    const gint64 begin = g_get_monotonic_time();
    for (int line = last - 50; line <= last; ++line) {
        PangoAttrList* list = colours.letters(line);
        EXPECT_EQ(list, nullptr);
        g_clear_pointer(&list, pango_attr_list_unref);
    }
    EXPECT_LT(g_get_monotonic_time() - begin, 200000); // waited for once, not for each line
    const gint64 end = begin + 30 * G_USEC_PER_SEC;
    while (again.empty() && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
    }
    EXPECT_EQ(again, (std::vector<int>{last - 50, last + 1}));
    PangoAttrList* list = colours.letters(last);
    EXPECT_NE(list, nullptr);
    g_clear_pointer(&list, pango_attr_list_unref);
}

TEST(OwnColoursTest, WithoutALanguageOrASchemeAllIsPlain) {
    OwnText text;
    text.load(kCode);
    OwnColours colours(text, [](int, int) {});
    EXPECT_EQ(colours.letters(2), nullptr);
    colours.set_language(languages().find("c"));
    EXPECT_EQ(colours.letters(2), nullptr);
    colours.finish();
    EXPECT_FALSE(colours.classes_of(2).empty()); // what a word is does not need a scheme
    colours.set_scheme(editor_scheme(true));
    PangoAttrList* list = colours.letters(2);
    EXPECT_NE(list, nullptr);
    g_clear_pointer(&list, pango_attr_list_unref);
    colours.set_language(nullptr);
    EXPECT_EQ(colours.letters(2), nullptr);
}

} // namespace
