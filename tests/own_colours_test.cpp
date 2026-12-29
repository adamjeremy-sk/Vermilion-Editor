// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the colours of our own text: as they always were, and right through any edits in
// what a layout has kept.

#include "ui/own_colours.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/language.h"
#include "own_text_util.h"
#include "text/text_layout.h"
#include "ui/editor_scheme.h"
#include "ui/languages.h"

namespace {

using vermilion::Letter;
using vermilion::LineRoom;
using vermilion::MeasuredLine;
using vermilion::OwnText;
using vermilion::TextLayout;
using vermilion::test::set_all;
using vermilion::ui::editor_scheme;
using vermilion::ui::languages;
using vermilion::ui::OwnColours;
using vermilion::ui::OwnViewMark;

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

// FNV-1a, the same on every machine.
std::string sum_of(const std::string& text) {
    std::uint64_t sum = 14695981039346656037ULL;
    for (const char byte : text) {
        sum = (sum ^ static_cast<unsigned char>(byte)) * 1099511628211ULL;
    }
    char out[17];
    std::snprintf(out, sizeof out, "%016llx", static_cast<unsigned long long>(sum));
    return out;
}

// How each sample looks in both schemes, character by character, against the sums in
// own_colours_looks.txt. They were taken when the same looks were also made for a GtkTextBuffer,
// and before that by GtkSourceView: another sum is another look. A line that is missing there is
// printed.
TEST(OwnColoursTest, EverySampleLooksAsItDid) {
    std::map<std::string, std::string> known;
    std::ifstream list(LOOKS);
    for (std::string name, scheme, sum; list >> name >> scheme >> sum;) {
        known[name + " " + scheme] = sum;
    }
    std::map<std::string, std::string> found;
    for (const auto& entry : std::filesystem::directory_iterator(SAMPLES)) {
        const vermilion::LanguageInfo* language =
            vermilion::ui::language_of_file(entry.path().string());
        if (language == nullptr || !entry.is_regular_file()) {
            continue;
        }
        std::ifstream file(entry.path());
        const std::string bytes((std::istreambuf_iterator<char>(file)),
                                std::istreambuf_iterator<char>());
        if (g_utf8_validate(bytes.data(), static_cast<gssize>(bytes.size()), nullptr) == FALSE ||
            bytes.find('\r') != std::string::npos) {
            continue;
        }
        for (const bool dark : {false, true}) {
            OwnText text;
            text.load(bytes);
            OwnColours ours(text, [](int, int) {});
            ours.set_scheme(editor_scheme(dark));
            ours.set_language(language);
            ours.finish();
            std::string all;
            for (int line = 0; line < text.state().lines(); ++line) {
                for (const std::string& look : looks_of(ours, text, line)) {
                    all += look + ";";
                }
                all += "\n";
            }
            found[entry.path().filename().string() + (dark ? " dark" : " light")] = sum_of(all);
        }
    }
    EXPECT_GT(found.size(), 40u);
    for (const auto& [which, sum] : found) {
        EXPECT_EQ(known[which], sum) << "LOOKS " << which << " " << sum;
    }
}

TEST(OwnColoursTest, WhoListensHearsOfTheLanguageAndOfLinesThatAreSomethingElseNow) {
    OwnText text;
    text.load("int a;\n/* two */\nint b;\nint c;\n");
    OwnColours colours(text, [](int, int) {});
    colours.set_language(languages().find("c"));
    colours.finish();
    int changed = 0;
    std::vector<std::pair<int, int>> lines;
    colours.listen([&] { ++changed; },
                   [&](int first, int last) { lines.emplace_back(first, last); });
    text.replace(text.line_start(1) + 6, text.line_start(1) + 6, "x"); // the comment goes on
    colours.finish();
    EXPECT_TRUE(lines.empty());
    text.replace(text.line_start(1) + 7, text.line_start(2) - 1, ""); // now to the text's end
    colours.finish();
    EXPECT_EQ(lines, (std::vector<std::pair<int, int>>{{2, 5}}));
    colours.set_language(languages().find("cpp"));
    EXPECT_EQ(changed, 1);
    colours.finish();
    EXPECT_NE(colours.classes_at(text.line_start(2)) & vermilion::kClassComment, 0);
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
        colours.wait_for_looks(); // on a slow computer some lines would be plain at first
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
            if (!colours.know(layout.lines() - 1, 0)) {
                // It takes longer than a drawing may: what is not read is plain, and asked for
                // again when it is.
                for (int line = 0; line < layout.lines(); ++line) {
                    layout.line(line);
                }
                colours.finish();
            }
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

// Each of these takes long by itself: a drawing waits for one of them, not for all.
TEST(OwnColoursTest, ADrawingDoesNotWaitForManySlowLines) {
    static constexpr int kLines = 12;
    std::string slow = "=>";
    for (int i = 0; i < 10000; ++i) {
        slow += "!>";
    }
    std::string code;
    for (int i = 0; i < kLines; ++i) {
        code += slow + "\n";
    }
    OwnText text;
    text.load(code);
    std::set<int> asked; // for the lines that are to be asked for once more
    OwnColours colours(text, [&asked](int first, int last) {
        for (int line = first; line < std::min(last, +kLines); ++line) {
            asked.insert(line);
        }
    });
    colours.set_scheme(editor_scheme(false));
    colours.set_language(languages().find("js"));
    ASSERT_TRUE(colours.reads());
    const auto draw = [&](int first, int last) {
        std::vector<int> plain;
        for (int line = first; line < last; ++line) {
            PangoAttrList* list = colours.letters(line);
            if (list == nullptr) {
                plain.push_back(line);
            }
            g_clear_pointer(&list, pango_attr_list_unref);
        }
        return plain;
    };
    asked.clear();
    std::vector<int> plain = draw(0, kLines);
    EXPECT_GE(plain.size(), static_cast<std::size_t>(kLines - 2));
    // Known, but its looks are not made.
    ASSERT_TRUE(colours.know(kLines - 1, 60 * G_USEC_PER_SEC));
    const gint64 end = g_get_monotonic_time() + 60 * G_USEC_PER_SEC;
    std::set<int> left(plain.begin(), plain.end());
    while (!left.empty() && g_get_monotonic_time() < end) {
        g_main_context_iteration(nullptr, FALSE);
        for (const int line : std::exchange(asked, {})) {
            if (draw(line, line + 1).empty()) {
                left.erase(line);
            }
        }
    }
    EXPECT_TRUE(left.empty());
    EXPECT_TRUE(draw(0, kLines).empty());

    // One slow line in each drawing: none pays for those of the drawings before.
    OwnColours calm(text, [](int, int) {});
    calm.set_scheme(editor_scheme(false));
    calm.set_language(languages().find("js"));
    ASSERT_TRUE(calm.know(kLines - 1, 60 * G_USEC_PER_SEC));
    for (int line = 0; line < kLines; ++line) {
        while (g_main_context_iteration(nullptr, FALSE) != FALSE) {
        }
        PangoAttrList* list = calm.letters(line);
        EXPECT_NE(list, nullptr) << line;
        g_clear_pointer(&list, pango_attr_list_unref);
    }

    OwnColours paper(text, [](int, int) {});
    paper.wait_for_looks();
    paper.set_scheme(editor_scheme(false));
    paper.set_language(languages().find("js"));
    ASSERT_TRUE(paper.know(kLines - 1, 60 * G_USEC_PER_SEC));
    for (int line = 0; line < kLines; ++line) {
        PangoAttrList* list = paper.letters(line);
        EXPECT_NE(list, nullptr) << line;
        g_clear_pointer(&list, pango_attr_list_unref);
    }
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
