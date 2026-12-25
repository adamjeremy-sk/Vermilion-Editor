// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests for text_for_editor and bytes_for_file: a file's bytes and the editor's text.

#include <gtest/gtest.h>

#include <glib.h>

#include <memory>
#include <string>
#include <vector>

#include "core/text_codec.h"

namespace {

using vermilion::bytes_for_file;
using vermilion::EditorText;
using vermilion::kUtf8Mark;
using vermilion::lf_endings;
using vermilion::LineEnding;
using vermilion::text_for_editor;
using vermilion::TextEncoding;
using vermilion::TextFormat;

EditorText read(const std::string& bytes, TextEncoding encoding) {
    return text_for_editor(std::make_shared<const std::string>(bytes), encoding);
}

std::string utf16(const std::u16string& units, bool big_endian) {
    std::string bytes;
    for (const char16_t unit : units) {
        const char high = static_cast<char>(unit >> 8);
        const char low = static_cast<char>(unit & 0xFF);
        bytes += big_endian ? high : low;
        bytes += big_endian ? low : high;
    }
    return bytes;
}

TEST(TextCodec, TheMarkIsNotInTheText) {
    const EditorText utf8 = read(std::string(kUtf8Mark) + "one\n", TextEncoding::Utf8);
    EXPECT_EQ(*utf8.text, "one\n");
    EXPECT_TRUE(utf8.bom);
    EXPECT_FALSE(utf8.verbatim);
    const EditorText little = read(utf16(u"\uFEFFone\n", false), TextEncoding::Utf16Le);
    EXPECT_EQ(*little.text, "one\n");
    EXPECT_TRUE(little.bom);
    const EditorText big = read(utf16(u"\uFEFFone\n", true), TextEncoding::Utf16Be);
    EXPECT_EQ(*big.text, "one\n");
    EXPECT_TRUE(big.bom);
}

// Only the first one is a mark; another is a character of the text.
TEST(TextCodec, ASecondMarkStays) {
    const std::string mark(kUtf8Mark);
    EXPECT_EQ(*read(mark + mark + "a", TextEncoding::Utf8).text, mark + "a");
    EXPECT_EQ(*read("a" + mark, TextEncoding::Utf8).text, "a" + mark);
}

TEST(TextCodec, EveryLineEndingIsAnLfAndIsCounted) {
    const EditorText mixed = read("a\r\nb\rc\n\r\r\n", TextEncoding::Utf8);
    EXPECT_EQ(*mixed.text, "a\nb\nc\n\n\n");
    EXPECT_EQ(mixed.endings.crlf, 2U);
    EXPECT_EQ(mixed.endings.cr, 2U);
    EXPECT_EQ(mixed.endings.lf, 1U);
    EXPECT_EQ(lf_endings("\r\r\n"), "\n\n");
}

TEST(TextCodec, Utf16LineEndingsAreCountedAsCharacters) {
    const EditorText text = read(utf16(u"a\r\nb\r\n", false), TextEncoding::Utf16Le);
    EXPECT_EQ(*text.text, "a\nb\n");
    EXPECT_EQ(text.endings.crlf, 2U);
    EXPECT_EQ(text.endings.lf + text.endings.cr, 0U);
    EXPECT_FALSE(text.bom);
}

TEST(TextCodec, BytesThatAreTheTextAreShared) {
    const auto bytes = std::make_shared<const std::string>("one\ntwo");
    const EditorText text = text_for_editor(bytes, TextEncoding::Utf8);
    EXPECT_EQ(text.text, bytes);
    EXPECT_TRUE(text.verbatim);
    EXPECT_EQ(*text_for_editor(nullptr, TextEncoding::Utf8).text, "");
}

// Bytes that mean nothing in the encoding stay as bytes that UTF-8 forbids.
TEST(TextCodec, WhatIsInvalidStaysInvalid) {
    for (const auto& [bytes, encoding] : std::vector<std::pair<std::string, TextEncoding>>{
             {"a\x81z", TextEncoding::Windows1252},
             {utf16(u"a\xD800z", false), TextEncoding::Utf16Le},
             {utf16(u"az", false) + "x", TextEncoding::Utf16Le},
             {"a\xFFz", TextEncoding::Utf8}}) {
        const EditorText text = read(bytes, encoding);
        EXPECT_EQ((*text.text)[0], 'a');
        EXPECT_FALSE(
            g_utf8_validate(text.text->data(), static_cast<gssize>(text.text->size()), nullptr));
    }
}

TEST(TextCodec, TheMarkAndTheLineEndingAreWritten) {
    TextFormat format;
    format.bom = true;
    format.line_ending = LineEnding::CrLf;
    EXPECT_EQ(bytes_for_file("a\nb\n", format).value(), std::string(kUtf8Mark) + "a\r\nb\r\n");
    format.encoding = TextEncoding::Utf16Be;
    EXPECT_EQ(bytes_for_file("a\n", format).value(), utf16(u"\uFEFFa\r\n", true));
    format = TextFormat{};
    format.line_ending = LineEnding::Cr;
    EXPECT_EQ(bytes_for_file("a\n\nb", format).value(), "a\r\rb");
    // Whatever ending got into the text counts as one.
    EXPECT_EQ(bytes_for_file("a\r\nb\rc\n", TextFormat{}).value(), "a\nb\nc\n");
}

TEST(TextCodec, ACharacterThatTheEncodingDoesNotHaveIsNamedWithItsLine) {
    TextFormat format;
    format.encoding = TextEncoding::Windows1252;
    const auto refused =
        bytes_for_file("caf\xC3\xA9\ntwo \xE6\xBC\xA2 more \xE6\xBC\xA2\n", format);
    ASSERT_FALSE(refused);
    EXPECT_NE(refused.error().message.find("Line 2"), std::string::npos) << refused.error().message;
    EXPECT_NE(refused.error().message.find("\xE6\xBC\xA2"), std::string::npos);
    EXPECT_NE(refused.error().message.find("Windows-1252"), std::string::npos);
}

// Every text comes back as it was, through every format, whatever stands at its start: that is
// where the mark used to be a character of the text.
TEST(TextCodec, EveryTextComesBack) {
    g_autoptr(GRand) random = g_rand_new_with_seed(20261225);
    const std::vector<std::string> pieces = {"\n", "\n", "a", "Z", " ", "\t", "\xC3\xA9", "x\n"};
    for (int round = 0; round < 3000; ++round) {
        std::string text;
        const int length = g_rand_int_range(random, 0, 12);
        for (int i = 0; i < length; ++i) {
            text += pieces[static_cast<std::size_t>(
                g_rand_int_range(random, 0, static_cast<int>(pieces.size())))];
        }
        TextFormat format;
        format.encoding = static_cast<TextEncoding>(g_rand_int_range(random, 0, 5));
        format.line_ending = static_cast<LineEnding>(g_rand_int_range(random, 0, 3));
        const bool wide =
            format.encoding == TextEncoding::Utf16Le || format.encoding == TextEncoding::Utf16Be;
        format.bom =
            wide || (format.encoding == TextEncoding::Utf8 && g_rand_boolean(random) != FALSE);
        const auto bytes = bytes_for_file(text, format);
        ASSERT_TRUE(bytes);
        const EditorText back = read(bytes.value(), format.encoding);
        ASSERT_EQ(*back.text, text);
        ASSERT_EQ(back.bom, format.bom);
    }
}

// iconv leaves the tag characters out without a word: such a save said "Saved" and had lost them.
TEST(TextCodec, ACharacterThatTheConverterWouldLeaveOutIsRefused) {
    const std::string text = "a\nb\xF3\xA0\x81\x81"
                             "c\n"; // U+E0041
    for (const TextEncoding encoding : {TextEncoding::Windows1252, TextEncoding::Latin1}) {
        TextFormat format;
        format.encoding = encoding;
        const auto refused = bytes_for_file(text, format);
        ASSERT_FALSE(refused);
        EXPECT_NE(refused.error().message.find("Line 2"), std::string::npos);
        EXPECT_NE(refused.error().message.find("U+E0041"), std::string::npos);
    }
    TextFormat wide;
    wide.encoding = TextEncoding::Utf16Le;
    ASSERT_TRUE(bytes_for_file(text, wide));
    EXPECT_EQ(*read(bytes_for_file(text, wide).value(), wide.encoding).text, text);
}

} // namespace
