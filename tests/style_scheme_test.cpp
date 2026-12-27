// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the colour schemes: what a style sets, parents, named colours, styles in place of
// others.

#include <gtest/gtest.h>

#include <memory>
#include <string>

#include "core/style_scheme.h"
#include "language_test_util.h"

namespace {

using namespace vermilion;

constexpr char kUnder[] = "<style-scheme id=\"under\"><color name=\"blue\" value=\"#0000FF\"/>"
                          "<style name=\"def:comment\" foreground=\"blue\" italic=\"true\"/>"
                          "<style name=\"def:string\" background=\"#EEEEEE\"/></style-scheme>";

std::shared_ptr<const StyleScheme> read(const std::string& text,
                                        std::shared_ptr<const StyleScheme> parent = nullptr) {
    auto scheme = StyleScheme::read(text, std::move(parent));
    EXPECT_TRUE(scheme.is_ok()) << (scheme.is_ok() ? "" : scheme.error().message);
    return scheme.is_ok() ? scheme.value() : nullptr;
}

TEST(StyleSchemeTest, WhatAStyleSets) {
    const auto scheme = read("<style-scheme id=\"a\"><style name=\"x\" foreground=\"#123456\" "
                             "line-background=\"#ABCDEF\" bold=\"true\" italic=\"false\" "
                             "underline=\"single\" strikethrough=\"yes\" scale=\"1.5\"/>"
                             "<style name=\"y\" underline=\"none\" scale=\"x-large\"/>"
                             "</style-scheme>");
    EXPECT_EQ(scheme->id(), "a");
    const TextStyle* x = scheme->find("x");
    ASSERT_NE(x, nullptr);
    EXPECT_EQ(x->foreground, "#123456");
    EXPECT_EQ(x->background, std::nullopt);
    EXPECT_EQ(x->line_background, "#ABCDEF");
    EXPECT_EQ(x->bold, true);
    EXPECT_EQ(x->italic, false);
    EXPECT_EQ(x->underline, true);
    EXPECT_EQ(x->strikethrough, true);
    EXPECT_EQ(x->scale, 1.5);
    EXPECT_EQ(scheme->find("y")->underline, false);
    EXPECT_EQ(scheme->find("y")->scale, 1.44);
    EXPECT_EQ(scheme->find("z"), nullptr);
}

TEST(StyleSchemeTest, AParentGivesItsStylesAndItsColours) {
    const auto scheme = read("<style-scheme id=\"over\">"
                             "<style name=\"def:string\" foreground=\"blue\"/>"
                             "<style name=\"other\" use-style=\"def:comment\" bold=\"true\"/>"
                             "</style-scheme>",
                             read(kUnder));
    EXPECT_EQ(scheme->find("def:comment")->foreground, "#0000FF");
    EXPECT_EQ(scheme->find("def:string")->foreground, "#0000FF");
    EXPECT_EQ(scheme->find("def:string")->background, std::nullopt); // it takes the whole place
    EXPECT_EQ(scheme->find("other")->italic, true);
    EXPECT_EQ(scheme->find("other")->bold, true);
}

TEST(StyleSchemeTest, StylesOverEachOther) {
    TextStyle under;
    under.foreground = "#111111";
    under.bold = true;
    under.scale = 2.0;
    TextStyle top;
    top.background = "#222222";
    top.bold = false;
    top.scale = 1.5;
    const TextStyle both = under.under(top);
    EXPECT_EQ(both.foreground, "#111111");
    EXPECT_EQ(both.background, "#222222");
    EXPECT_EQ(both.bold, false);
    EXPECT_EQ(both.scale, 3.0);
    EXPECT_TRUE(TextStyle{}.empty());
    EXPECT_FALSE(both.empty());
}

TEST(StyleSchemeTest, AStyleOfALanguageHasOneThatStandsInForIt) {
    const auto scheme = read(kUnder);
    const auto language = test::all_languages().highlighter("c");
    ASSERT_NE(language, nullptr);
    EXPECT_EQ(scheme->find("c:comment"), nullptr);
    EXPECT_EQ(scheme->find("c:comment", language->language()), scheme->find("def:comment"));
    EXPECT_EQ(scheme->find("c:nothing", language->language()), nullptr);
}

TEST(StyleSchemeTest, WhatIsNoSchemeIsRefused) {
    EXPECT_FALSE(StyleScheme::read("", nullptr).is_ok());
    EXPECT_FALSE(StyleScheme::read("<language id=\"a\"/>", nullptr).is_ok());
    EXPECT_FALSE(StyleScheme::read("<style-scheme/>", nullptr).is_ok());
    EXPECT_FALSE(StyleScheme::read("<style-scheme id=\"a\"><style name=\"x\" use-style=\"y\"/>"
                                   "</style-scheme>",
                                   nullptr)
                     .is_ok());
}

TEST(StyleSchemeTest, TheSchemesOfTheProgramCanBeRead) {
    const std::string folder = VERMILION_SCHEME_DIR;
    for (const char* name : {"classic.xml", "classic-dark.xml"}) {
        const auto scheme = read(test::read_whole(folder + "/" + name));
        ASSERT_NE(scheme, nullptr);
        EXPECT_TRUE(scheme->find("text")->foreground.has_value());
        EXPECT_NE(scheme->find("def:comment"), nullptr);
    }
}

} // namespace
