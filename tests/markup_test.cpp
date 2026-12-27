// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the small XML reader: elements, attributes, text, and what it refuses.

#include <gtest/gtest.h>

#include <string>

#include "core/markup.h"

namespace {

using namespace vermilion;

TEST(MarkupTest, ElementsWithTheirAttributesAndText) {
    const auto read = parse_markup("<?xml version=\"1.0\"?>\n<!-- a comment -->\n"
                                   "<list id='one'><item a=\"1 &lt; 2\">text &amp; more</item>"
                                   "<item/></list>\n");
    ASSERT_TRUE(read.is_ok()) << read.error().message;
    const MarkupNode& root = read.value();
    EXPECT_EQ(root.name, "list");
    ASSERT_NE(root.attribute("id"), nullptr);
    EXPECT_EQ(*root.attribute("id"), "one");
    EXPECT_EQ(root.attribute("other"), nullptr);
    ASSERT_EQ(root.children.size(), 2u);
    EXPECT_EQ(*root.children[0].attribute("a"), "1 < 2");
    EXPECT_EQ(root.children[0].text, "text & more");
    EXPECT_TRUE(root.children[1].text.empty());
}

TEST(MarkupTest, TheFirstPieceOfTextThatIsNotBlank) {
    const auto read = parse_markup("<a>\n  <!-- one -->pattern<b/>other</a>");
    ASSERT_TRUE(read.is_ok());
    EXPECT_EQ(read.value().text, "pattern");
    const auto section = parse_markup("<a><![CDATA[x < y & z]]></a>");
    ASSERT_TRUE(section.is_ok());
    EXPECT_EQ(section.value().text, "x < y & z");
}

TEST(MarkupTest, WhatIsNoWholeDocumentIsRefused) {
    for (const char* text : {"", "text", "<a>", "<a></b>", "<a/><b/>", "<a b=1/>", "<a>\xff</a>"}) {
        EXPECT_FALSE(parse_markup(text).is_ok()) << text;
    }
}

TEST(MarkupTest, EntitiesOfItsOwnAndEndlessNestingAreRefused) {
    EXPECT_FALSE(parse_markup("<!DOCTYPE a [<!ENTITY b \"bbbb\">]><a>&b;&b;</a>").is_ok());
    std::string deep;
    for (int i = 0; i < 5000; ++i) {
        deep += "<a>";
    }
    EXPECT_FALSE(parse_markup(deep).is_ok());
}

} // namespace
