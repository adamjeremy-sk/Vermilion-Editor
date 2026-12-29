// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the two colour schemes in the program: their colours, their parents, and their CSS.

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <memory>
#include <string>

#include "ui/editor_scheme.h"

namespace {

using vermilion::StyleScheme;
using vermilion::TextStyle;
using vermilion::ui::editor_scheme;
using vermilion::ui::scheme_colour;
using vermilion::ui::scheme_css;

using Colour = std::optional<std::string> TextStyle::*;

// The colour that the scheme's style sets, "" when it sets none, and "(no style)" when the scheme
// has no style of that name.
std::string colour_of(bool dark, const char* name, Colour which) {
    const TextStyle* style = editor_scheme(dark)->find(name);
    return style == nullptr ? "(no style)" : (style->*which).value_or("");
}

std::string row(bool dark, const char* name) {
    return colour_of(dark, name, &TextStyle::line_background);
}

TEST(EditorSchemeTest, LightAndDarkAreTwoSchemes) {
    ASSERT_NE(editor_scheme(false), nullptr);
    ASSERT_NE(editor_scheme(true), nullptr);
    EXPECT_EQ(editor_scheme(false)->id(), "vermilion-classic");
    EXPECT_EQ(editor_scheme(true)->id(), "vermilion-classic-dark");
    EXPECT_EQ(editor_scheme(true), editor_scheme(true));
}

TEST(EditorSchemeTest, TheCurrentLineAndItsNumberAreBlue) {
    for (const char* name : {"current-line", "current-line-number"}) {
        EXPECT_EQ(colour_of(false, name, &TextStyle::background), "#DCE6F5");
        EXPECT_EQ(colour_of(true, name, &TextStyle::background), "#2C3A4F");
    }
}

TEST(EditorSchemeTest, EveryOtherStyleComesFromTheClassicParents) {
    for (const bool dark : {false, true}) {
        EXPECT_NE(editor_scheme(dark)->find("text"), nullptr);
        EXPECT_NE(editor_scheme(dark)->find("def:comment"), nullptr);
        EXPECT_NE(editor_scheme(dark)->find("bracket-match"), nullptr);
    }
}

TEST(EditorSchemeTest, TheRowsOfTheCompareWindowHaveTheirColours) {
    EXPECT_EQ(row(false, "vermilion:diff-removed"), "#FFE7EA");
    EXPECT_EQ(row(false, "vermilion:diff-added"), "#D3F6D8");
    EXPECT_EQ(row(false, "vermilion:diff-changed"), "#FFEE9E");
    EXPECT_EQ(row(false, "vermilion:diff-filler"), "#E2E2E2");
    EXPECT_EQ(row(false, "vermilion:diff-marker"), "#CFCFCF");
    EXPECT_EQ(row(true, "vermilion:diff-removed"), "#461529");
    EXPECT_EQ(row(true, "vermilion:diff-added"), "#0F2D1B");
    EXPECT_EQ(row(true, "vermilion:diff-changed"), "#2D2706");
    EXPECT_EQ(row(true, "vermilion:diff-filler"), "#262626");
    EXPECT_EQ(row(true, "vermilion:diff-marker"), "#3C3C3C");
    // Only the row is coloured: the text keeps its own background and colours.
    EXPECT_EQ(colour_of(false, "vermilion:diff-changed", &TextStyle::background), "");
    EXPECT_EQ(colour_of(true, "vermilion:diff-changed", &TextStyle::background), "");
}

TEST(EditorSchemeTest, TheBandOfTheCurrentChangeHasItsStrongerColours) {
    EXPECT_EQ(row(false, "vermilion:diff-current-removed"), "#FFC4C9");
    EXPECT_EQ(row(false, "vermilion:diff-current-added"), "#9AE6A6");
    EXPECT_EQ(row(false, "vermilion:diff-current-changed"), "#FFD84D");
    EXPECT_EQ(row(false, "vermilion:diff-current-filler"), "#CACACA");
    EXPECT_EQ(row(true, "vermilion:diff-current-removed"), "#651C3A");
    EXPECT_EQ(row(true, "vermilion:diff-current-added"), "#0F4025");
    EXPECT_EQ(row(true, "vermilion:diff-current-changed"), "#413808");
    EXPECT_EQ(row(true, "vermilion:diff-current-filler"), "#343434");
}

TEST(EditorSchemeTest, TheTextOfAMarkerIsGrey) {
    EXPECT_EQ(colour_of(false, "vermilion:diff-marker", &TextStyle::foreground), "#505050");
    EXPECT_EQ(colour_of(true, "vermilion:diff-marker", &TextStyle::foreground), "#B4B4B4");
}

TEST(EditorSchemeTest, AColourOrTheOneInItsPlace) {
    constexpr GdkRGBA kOther{0.5F, 0.0F, 0.0F, 1.0F};
    const StyleScheme* scheme = editor_scheme(false).get();
    EXPECT_EQ(scheme_colour(scheme, "current-line", &TextStyle::background, kOther).blue,
              static_cast<float>(0xF5) / 255.0F);
    for (const GdkRGBA& colour :
         {scheme_colour(nullptr, "text", &TextStyle::foreground, kOther),
          scheme_colour(scheme, nullptr, &TextStyle::foreground, kOther),
          scheme_colour(scheme, "no such style", &TextStyle::foreground, kOther),
          scheme_colour(scheme, "current-line", &TextStyle::foreground, kOther)}) {
        EXPECT_TRUE(gdk_rgba_equal(&colour, &kOther));
    }
}

TEST(EditorSchemeTest, TheLookOfAWholeViewAsAStyleSheet) {
    const std::string css = scheme_css(*editor_scheme(true));
    EXPECT_NE(css.find("textview.vm-scheme-vermilion-classic-dark text {"), std::string::npos);
    EXPECT_NE(css.find("textview.vm-scheme-vermilion-classic-dark border gutter {"),
              std::string::npos);
    EXPECT_NE(css.find("caret-color: "), std::string::npos);
    const auto nothing = StyleScheme::read("<style-scheme id=\"nothing\"/>", nullptr);
    EXPECT_EQ(scheme_css(*nothing.value()), "");
}

} // namespace
