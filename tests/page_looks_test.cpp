// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of what lies over and under a document's letters, read back from the pixels on a real
// display (they skip without one); and of the parts that spell checking looks at.

#include "ui/page_looks.h"

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "core/language.h"
#include "diff_pixels.h"
#include "flow/checked_regions.h"
#include "ui/editor_scheme.h"
#include "ui/languages.h"
#include "ui/row_scroll.h"

namespace {

using namespace vermilion::ui;
using vermilion::OwnText;
using vermilion::PlaceRange;
using vermilion::TextMatch;
using vermilion::TextRanges;

// A colour of the light scheme, as it is in a picture.
std::string ground_of(const char* style) {
    const GdkRGBA colour = scheme_colour(editor_scheme(false).get(), style,
                                         &vermilion::TextStyle::background, GdkRGBA{});
    const auto part = [](float share) { return static_cast<int>(share * 255 + 0.5F); };
    char text[8];
    std::snprintf(text, sizeof text, "#%02X%02X%02X", part(colour.red), part(colour.green),
                  part(colour.blue));
    return text;
}

class PageLooksTest : public testing::Test {
protected:
    static void SetUpTestSuite() { display_ = gtk_init_check() != FALSE; }
    void SetUp() override {
        if (!display_) {
            GTEST_SKIP() << "no display";
        }
        window_ = gtk_window_new();
        gtk_window_set_default_size(GTK_WINDOW(window_), 500, 300);
        GtkWidget* scrolled = gtk_scrolled_window_new();
        view = own_view_new(text);
        own_view_set_wrap(view, false);
        looks = std::make_unique<PageLooks>(view, text);
        looks->set_scheme(editor_scheme(false));
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), view);
        gtk_window_set_child(GTK_WINDOW(window_), scrolled);
        gtk_window_present(GTK_WINDOW(window_));
        diff_pixels::wait_drawn(view);
    }
    void TearDown() override {
        looks.reset();
        if (window_ != nullptr) {
            gtk_window_destroy(GTK_WINDOW(window_));
        }
    }

    // With the ground of the view, so that it begins at the view's corner.
    diff_pixels::Picture picture() const {
        return diff_pixels::picture_of(gtk_widget_get_parent(view));
    }

    // Where a colour is in the row: "3-7" for the places from 3 up to 7, looked at near its foot,
    // or at its top, where no letter is.
    static constexpr int kTop = -1;
    std::string places_of(const std::string& colour, int row = 0, int above_foot = 1) const {
        diff_pixels::wait_drawn(view);
        const diff_pixels::Picture shot = picture();
        const double height = own_view_row_height(view);
        const int y = above_foot == kTop ? static_cast<int>(row * height)
                                         : static_cast<int>((row + 1) * height) - above_foot;
        const double left = own_view_scroll(view).left();
        vermilion::TextLayout& layout = own_view_layout(view);
        std::string found;
        int first = -1;
        int last = -1;
        for (int x = 0; x <= shot.width; ++x) {
            if (x < shot.width && shot.at(x, y) == colour) {
                first = first < 0 ? x : first;
                last = x;
            } else if (first >= 0 && x > last + 4) { // the gap between two dots is none
                const auto place = [&](double at) {
                    return layout.place_at({row, 0}, at - left) - text.line_start(row);
                };
                found += (found.empty() ? "" : " ") + std::to_string(place(first)) + "-" +
                         std::to_string(place(last + 1));
                first = -1;
            }
        }
        return found;
    }

    OwnText text;
    GtkWidget* view = nullptr;
    std::unique_ptr<PageLooks> looks;

private:
    static inline bool display_ = false;
    GtkWidget* window_ = nullptr;
};

TEST_F(PageLooksTest, MatchesAreBehindTheirLettersWhereverTheyGo) {
    text.load("one two one\nand one\n");
    std::vector<TextMatch> matches{{0, 3}, {8, 11}, {16, 19}};
    looks->show_matches(&matches);
    EXPECT_EQ(places_of(ground_of("search-match")), "0-3 8-11");
    EXPECT_EQ(places_of(ground_of("search-match"), 1), "4-7");
    matches = {{0, 3}, {3, 8}, {10, 14}}; // two that touch, and one over the line's end
    looks->show_matches(&matches);
    EXPECT_EQ(places_of(ground_of("search-match")), "0-8 10-11");
    EXPECT_EQ(places_of(ground_of("search-match"), 1), "0-2");
    looks->show_matches(nullptr);
    EXPECT_EQ(places_of(ground_of("search-match")), "");
}

// Only those in view are looked for: a line may have a hundred thousand.
TEST_F(PageLooksTest, ALineFullOfMatchesIsDrawnQuickly) {
    std::string line;
    std::vector<TextMatch> matches;
    for (int i = 0; i < 100000; ++i) {
        matches.push_back({i * 4, i * 4 + 2});
        line += "ab, ";
    }
    text.load(line);
    looks->show_matches(&matches);
    diff_pixels::wait_drawn(view);
    text.select({200000, 200000});
    own_view_show_cursor(view);
    const gint64 begin = g_get_monotonic_time();
    for (int i = 0; i < 20; ++i) {
        diff_pixels::wait_drawn(view);
    }
    EXPECT_LT(g_get_monotonic_time() - begin, 2 * G_USEC_PER_SEC);
    EXPECT_NE(places_of(ground_of("search-match")), "");
}

TEST_F(PageLooksTest, MisspeltWordsHaveDotsOverEverything) {
    text.load("Hello wrold\nx\n");
    TextRanges misspelt(text.characters());
    misspelt.put(6, 11, {{6, 11}});
    looks->show_misspelt(&misspelt);
    EXPECT_EQ(places_of(kMisspeltLight), "6-11");
    EXPECT_EQ(places_of(kMisspeltLight, 1), "");
    text.select({0, 11});
    EXPECT_EQ(places_of(kMisspeltLight), "6-11");
    looks->set_misspelt_colour(diff_pixels::rgba(kMisspeltDark));
    EXPECT_EQ(places_of(kMisspeltDark), "6-11");
    looks->show_misspelt(nullptr);
    EXPECT_EQ(places_of(kMisspeltDark), "");
}

TEST_F(PageLooksTest, AWrappedWordHasDotsInEachRow) {
    own_view_set_wrap(view, true);
    text.load("x " + std::string(200, 'q'));
    diff_pixels::wait_drawn(view);
    ASSERT_GE(own_view_layout(view).line(0)->rows(), 3);
    TextRanges misspelt(text.characters());
    misspelt.put(2, 202, {{2, 202}});
    looks->show_misspelt(&misspelt);
    diff_pixels::wait_drawn(view);
    const diff_pixels::Picture shot = picture();
    for (const int row : {1, 2}) { // the word has a row of its own to begin with
        const int y = static_cast<int>((row + 1) * own_view_row_height(view)) - 1;
        int dots = 0;
        for (int x = 0; x < shot.width; ++x) {
            dots += shot.at(x, y) == kMisspeltLight ? 1 : 0;
        }
        EXPECT_GT(dots, 50) << "row " << row;
    }
}

TEST_F(PageLooksTest, ThePairAtTheCursorIsShadedAndGoesWithTheText) {
    text.load("f(a)\n[b]\n");
    text.select({1, 1});
    looks->set_brackets(true);
    EXPECT_EQ(looks->shaded(), (std::vector<int>{1, 3}));
    EXPECT_EQ(places_of(ground_of("bracket-match"), 0, kTop), "1-2 3-4");
    // While somebody types the pair stays with its letters, until the cursor rests.
    text.type("xy");
    EXPECT_EQ(looks->shaded(), (std::vector<int>{3, 5}));
    EXPECT_EQ(places_of(ground_of("bracket-match"), 0, kTop), "3-4 5-6");
    text.select({8, 8});
    EXPECT_TRUE(diff_pixels::spin_until(
        [this] { return looks->shaded() == std::vector<int>{7, 9} || text.all().empty(); }));
    EXPECT_EQ(places_of(ground_of("bracket-match"), 0, kTop), "");
    EXPECT_EQ(places_of(ground_of("bracket-match"), 1, kTop), "0-1 2-3");
    text.replace(9, 10, ""); // one of the two goes
    EXPECT_EQ(looks->shaded(), (std::vector<int>{7}));
    looks->set_brackets(false);
    EXPECT_EQ(places_of(ground_of("bracket-match"), 1, kTop), "");
}

TEST_F(PageLooksTest, BracketsInCommentsAreTheirOwn) {
    text.load("( /* ) */ )");
    looks->colours().set_language(languages().find("c"));
    looks->colours().finish();
    ASSERT_TRUE(looks->pair_at(0).has_value());
    EXPECT_EQ(looks->pair_at(0)->other, 10);
}

// Outside the block around the cursor the letters are dimmed, and nothing else is.
TEST_F(PageLooksTest, TheLensDimsWhatIsOutsideTheBlock) {
    text.load("one\nf {\n    two\n    three\n}\nfour\n");
    const auto dimmed = [this] {
        std::string lines;
        for (int line = 0; line < text.state().lines() - 1; ++line) {
            lines += looks->dimmed(line) ? 'd' : '.';
        }
        return lines;
    };
    const auto rest = [this] {
        const gint64 end = g_get_monotonic_time() + (PageLooks::kRestMs + 50) * 1000;
        while (g_get_monotonic_time() < end) {
            g_main_context_iteration(nullptr, FALSE);
        }
        diff_pixels::wait_drawn(view);
    };
    // The darkest pixel of a line, from 0 (black) to 255.
    const auto darkest = [this](int line) {
        const diff_pixels::Picture shot = picture();
        const double height = own_view_row_height(view);
        int least = 255;
        for (int y = static_cast<int>(line * height); y < static_cast<int>((line + 1) * height);
             ++y) {
            for (int x = 0; x < 60; ++x) {
                least = std::min(least, std::stoi(shot.at(x, y).substr(1, 2), nullptr, 16));
            }
        }
        return least;
    };
    text.select({14, 14});
    rest();
    EXPECT_EQ(dimmed(), "......"); // off at first
    EXPECT_LT(darkest(0), 60);
    looks->set_lens(true, 4);
    EXPECT_EQ(dimmed(), "d....d");
    diff_pixels::wait_drawn(view);
    EXPECT_NEAR(darkest(0), 255 * (1 - PageLooks::kDimmed), 25);
    EXPECT_LT(darkest(1), 60);
    EXPECT_LT(darkest(4), 60);
    // The block has a band: at the right edge no letter is in the way.
    const auto edge = [this](int line) {
        const diff_pixels::Picture shot = picture();
        const double height = own_view_row_height(view);
        return std::stoi(shot.at(400, static_cast<int>((line + 0.5) * height)).substr(1, 2),
                         nullptr, 16);
    };
    EXPECT_EQ(edge(0), 255);
    EXPECT_EQ(edge(5), 255);
    int before = 255;
    for (const auto band :
         {vermilion::LensBand::Soft, vermilion::LensBand::Medium, vermilion::LensBand::Strong}) {
        looks->set_lens(true, 4, band);
        diff_pixels::wait_drawn(view);
        EXPECT_LT(edge(1), before); // each a step stronger
        EXPECT_EQ(edge(1), edge(4));
        EXPECT_EQ(edge(5), 255);
        before = edge(1);
    }
    looks->set_lens(true, 4);
    // What is typed is followed at once, before the cursor rests.
    text.replace(0, 0, "zero\n");
    EXPECT_EQ(dimmed(), "dd....d");
    text.replace(0, 5, "");
    // A line with a match, and one that is selected.
    std::vector<TextMatch> matches{{1, 2}};
    looks->show_matches(&matches);
    EXPECT_EQ(dimmed(), ".....d");
    looks->show_matches(nullptr);
    text.select({text.characters() - 2, 14});
    rest();
    EXPECT_EQ(dimmed(), "d.....");
    // At the outermost level there is no block.
    text.select({0, 0});
    rest();
    EXPECT_EQ(dimmed(), "......");
    EXPECT_LT(darkest(5), 60);
    text.select({14, 14});
    rest();
    looks->set_lens(false, 4);
    EXPECT_EQ(dimmed(), "......");
}

// What is dimmed can still be read: 4.5 to 1 is what a page of words is to have, and 3 to 1 what
// large letters need, in both schemes.
TEST(LensTest, DimmedLettersKeepTheirContrast) {
    const auto light = [](const GdkRGBA& colour) {
        const auto part = [](double share) {
            return share <= 0.04045 ? share / 12.92 : std::pow((share + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * part(colour.red) + 0.7152 * part(colour.green) + 0.0722 * part(colour.blue);
    };
    for (const bool dark : {false, true}) {
        const auto scheme = editor_scheme(dark);
        const GdkRGBA ground =
            scheme_colour(scheme.get(), "text", &vermilion::TextStyle::background, GdkRGBA{});
        const auto contrast = [&](const char* style) {
            GdkRGBA colour =
                scheme_colour(scheme.get(), style, &vermilion::TextStyle::foreground, GdkRGBA{});
            constexpr auto kKept = static_cast<float>(PageLooks::kDimmed);
            colour.red = colour.red * kKept + ground.red * (1 - kKept);
            colour.green = colour.green * kKept + ground.green * (1 - kKept);
            colour.blue = colour.blue * kKept + ground.blue * (1 - kKept);
            const double one = light(colour) + 0.05;
            const double other = light(ground) + 0.05;
            return std::max(one, other) / std::min(one, other);
        };
        EXPECT_GE(contrast("text"), 4.5) << dark;
        EXPECT_GE(contrast("def:comment"), 3.0) << dark;
    }
}

TEST_F(PageLooksTest, BytesThatAreNoTextStayMarked) {
    text.load("ab\\FFcd\n");
    looks->set_wrong({{2, 5}});
    EXPECT_TRUE(looks->has_wrong());
    const std::string ground = [this] {
        diff_pixels::wait_drawn(view);
        const diff_pixels::Picture shot = picture();
        const auto x =
            static_cast<int>(own_view_scroll(view).left() + own_view_layout(view).x_of(3));
        return shot.at(x, static_cast<int>(own_view_row_height(view)) - 1);
    }();
    text.replace(0, 0, "x");
    if (ground != "#FFFFFF") { // the scheme gives it a ground
        EXPECT_EQ(places_of(ground), "3-6");
    }
    text.replace(0, 8, "");
    EXPECT_FALSE(looks->has_wrong());
}

// The same as character by character, wherever a piece begins and ends.
TEST(CheckedRegionsTest, AnyPieceHasWhatIsCheckedCharacterByCharacter) {
    std::string code;
    for (int i = 0; i < 20; ++i) {
        code += "int é = f(\"ünd %d\", 'x'); // größe\n/* zwei\n\nZeilen */ return; \"\n";
    }
    OwnText text;
    text.load(code);
    OwnColours colours(text, [](int, int) {});
    colours.set_language(languages().find("c"));
    colours.finish();
    const auto classes = [&colours](int line) -> decltype(auto) {
        return colours.classes_of(line);
    };
    std::string all;
    for (int at = 0; at < text.characters(); ++at) {
        all += (colours.classes_at(at) & vermilion::kClassNoSpellCheck) != 0 ? '-' : 'x';
    }
    EXPECT_NE(all.find('-'), std::string::npos);
    EXPECT_NE(all.find('x'), std::string::npos);
    std::mt19937 random(5);
    const auto size = static_cast<unsigned>(text.characters());
    for (int round = 0; round < 500; ++round) {
        const auto one = static_cast<int>(random() % (size + 1));
        const auto two = static_cast<int>(random() % (size + 1));
        const int from = std::min(one, two);
        const int to = std::max(one, two);
        std::string is(static_cast<std::size_t>(to - from), '-');
        for (const auto& range : vermilion::checked_regions(text, from, to, classes)) {
            ASSERT_LE(range.end, is.size());
            is.replace(range.begin, range.end - range.begin, range.end - range.begin, 'x');
        }
        ASSERT_EQ(is, all.substr(static_cast<std::size_t>(from), is.size())) << from << " " << to;
    }
}

TEST(CheckedRegionsTest, APieceOfAnEnormousLineCostsNoMoreThanAnother) {
    std::string line = "[";
    for (int i = 0; i < 20000; ++i) {
        line += "{\"name\": \"a word\", \"n\": 12},";
    }
    OwnText text;
    text.load(line);
    OwnColours colours(text, [](int, int) {});
    colours.set_language(languages().find("json"));
    colours.finish();
    const auto classes = [&colours](int at) -> decltype(auto) { return colours.classes_of(at); };
    const gint64 before = g_get_monotonic_time();
    for (int from = 0; from < 400000; from += 40000) {
        const bool any = !vermilion::checked_regions(text, from, from + 8192, classes).empty();
        EXPECT_TRUE(any || from > 0) << from;
    }
    EXPECT_LT(g_get_monotonic_time() - before, 2 * G_USEC_PER_SEC);
}

} // namespace
