// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the copy of a document that is printed. They need a display for the text buffers' tags.

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <string>

#include "own_text_util.h"
#include "print_test_util.h"
#include "ui/editor_scheme.h"
#include "ui/print_text.h"

namespace {

using print_test::document;
using vermilion::ui::PrintPart;
using vermilion::ui::PrintText;

class PrintTextTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!print_test::display()) {
            GTEST_SKIP() << "no display";
        }
    }
};

// The colours that `line` gets, as "begin-end #rrggbb;" for each run.
std::string colours(PrintText& text, std::size_t line) {
    const PrintPart all = text.all();
    text.colour_lines(all, 0, all.lines());
    const auto list = text.attributes(all, line, 0, text.line(all, line).size());
    std::string result;
    GSList* attributes = pango_attr_list_get_attributes(list.get());
    for (GSList* at = attributes; at != nullptr; at = at->next) {
        auto* attribute = static_cast<PangoAttribute*>(at->data);
        if (attribute->klass->type == PANGO_ATTR_FOREGROUND) {
            char* colour =
                pango_color_to_string(&reinterpret_cast<PangoAttrColor*>(attribute)->color);
            result += std::to_string(attribute->start_index) + "-" +
                      std::to_string(attribute->end_index) + " " + colour + ";";
            g_free(colour);
        }
        pango_attribute_destroy(attribute);
    }
    g_slist_free(attributes);
    return result;
}

TEST_F(PrintTextTest, LinesWithoutTheirEndsAndNoLineAfterTheLastEnd) {
    const auto page = document("one\r\ntwo\n\nfour\n");
    PrintText text = page->printed();
    const PrintPart all = text.all();
    ASSERT_EQ(all.lines(), 4U);
    EXPECT_EQ(text.line(all, 0), "one");
    EXPECT_EQ(text.line(all, 1), "two");
    EXPECT_EQ(text.line(all, 2), "");
    EXPECT_EQ(text.line(all, 3), "four");
    EXPECT_FALSE(text.has_selection());
}

TEST_F(PrintTextTest, AnEmptyDocumentHasOneLine) {
    const auto page = document("");
    PrintText text = page->printed();
    ASSERT_EQ(text.all().lines(), 1U);
    EXPECT_EQ(text.line(text.all(), 0), "");
}

TEST_F(PrintTextTest, TheSelectionBeginsAndEndsInsideItsLines) {
    const auto page = document("one\ntwo\nthree\n");
    page->text.select({9, 5}); // backwards, "wo\nt"
    PrintText text = page->printed();
    ASSERT_TRUE(text.has_selection());
    const PrintPart part = text.selection();
    ASSERT_EQ(part.lines(), 2U);
    EXPECT_EQ(part.first_line, 1);
    EXPECT_EQ(text.line(part, 0), "wo");
    EXPECT_EQ(text.line(part, 1), "t");
}

TEST_F(PrintTextTest, ASelectionOfWholeLinesHasNoEmptyLastLine) {
    const auto page = document("one\ntwo\nthree\n");
    page->text.select({0, 8});
    PrintText text = page->printed();
    EXPECT_EQ(text.selection().lines(), 2U);
}

TEST_F(PrintTextTest, WhatComesAfterDoesNotChangeTheCopy) {
    const auto page = document("before\n");
    PrintText text = page->printed();
    vermilion::test::set_all(page->text, "after");
    EXPECT_EQ(text.line(text.all(), 0), "before");
}

TEST_F(PrintTextTest, TheLanguageGivesColoursInBytes) {
    const auto page = document("/* \u00e9 */ int a;\n", "c");
    PrintText text = page->printed();
    const std::string got = colours(text, 0);
    EXPECT_EQ(got.rfind("0-8 #", 0), 0U) << got; // the comment: seven characters, eight bytes
    EXPECT_NE(got.find(";9-12 #"), std::string::npos) << got;
}

TEST_F(PrintTextTest, PlainTextHasNoColours) {
    const auto page = document("int a = 1;\n");
    PrintText text = page->printed();
    EXPECT_EQ(colours(text, 0), "");
}

} // namespace
