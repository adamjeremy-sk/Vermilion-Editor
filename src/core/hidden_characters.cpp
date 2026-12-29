// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The characters that show nothing, and the table of the places where they are needed.

#include "core/hidden_characters.h"

#include <algorithm>
#include <initializer_list>
#include <iterator>

namespace vermilion {

namespace {

struct Range {
    gunichar first;
    gunichar last;
};

// In order. What Unicode calls ignorable, control characters apart, with the separators.
constexpr Range kHidden[] = {
    {0x00AD, 0x00AD},   {0x034F, 0x034F},   {0x061C, 0x061C}, {0x115F, 0x1160}, {0x17B4, 0x17B5},
    {0x180B, 0x180F},   {0x200B, 0x200F},   {0x2028, 0x202E}, {0x2060, 0x206F}, {0x3164, 0x3164},
    {0xFE00, 0xFE0F},   {0xFEFF, 0xFEFF},   {0xFFA0, 0xFFA0}, {0xFFF0, 0xFFFB}, {0x1BCA0, 0x1BCA3},
    {0x1D173, 0x1D17A}, {0xE0000, 0xE0FFF},
};

bool is_hidden(gunichar c) {
    const auto* const next = std::find_if(std::begin(kHidden), std::end(kHidden),
                                          [c](const Range& range) { return c <= range.last; });
    return next != std::end(kHidden) && c >= next->first;
}

bool of_script(gunichar c, std::initializer_list<GUnicodeScript> scripts) {
    return std::find(scripts.begin(), scripts.end(), g_unichar_get_script(c)) != scripts.end();
}

// What a neighbour can be. 0 stands for none.
bool anything(gunichar /*c*/) {
    return true;
}

bool in_word(gunichar c) {
    return !is_hidden(c) && (g_unichar_isalnum(c) != FALSE || g_unichar_ismark(c) != FALSE);
}

// Its letters take other forms beside each other, which a joiner asks for or prevents.
bool joining(gunichar c) {
    return in_word(c) &&
           of_script(
               c,
               {G_UNICODE_SCRIPT_ARABIC,     G_UNICODE_SCRIPT_SYRIAC,   G_UNICODE_SCRIPT_MANDAIC,
                G_UNICODE_SCRIPT_NKO,        G_UNICODE_SCRIPT_ADLAM,    G_UNICODE_SCRIPT_MONGOLIAN,
                G_UNICODE_SCRIPT_DEVANAGARI, G_UNICODE_SCRIPT_BENGALI,  G_UNICODE_SCRIPT_GURMUKHI,
                G_UNICODE_SCRIPT_GUJARATI,   G_UNICODE_SCRIPT_ORIYA,    G_UNICODE_SCRIPT_TAMIL,
                G_UNICODE_SCRIPT_TELUGU,     G_UNICODE_SCRIPT_KANNADA,  G_UNICODE_SCRIPT_MALAYALAM,
                G_UNICODE_SCRIPT_SINHALA,    G_UNICODE_SCRIPT_KHMER,    G_UNICODE_SCRIPT_MYANMAR,
                G_UNICODE_SCRIPT_BALINESE,   G_UNICODE_SCRIPT_JAVANESE, G_UNICODE_SCRIPT_NEWA,
                G_UNICODE_SCRIPT_TIRHUTA});
}

// It has no blanks between words, and the place where a line may end is marked.
bool unspaced(gunichar c) {
    return in_word(c) && of_script(c, {G_UNICODE_SCRIPT_THAI, G_UNICODE_SCRIPT_LAO,
                                       G_UNICODE_SCRIPT_KHMER, G_UNICODE_SCRIPT_MYANMAR,
                                       G_UNICODE_SCRIPT_TAI_THAM, G_UNICODE_SCRIPT_NEW_TAI_LUE,
                                       G_UNICODE_SCRIPT_BALINESE, G_UNICODE_SCRIPT_JAVANESE});
}

bool mongolian(gunichar c) {
    return in_word(c) && of_script(c, {G_UNICODE_SCRIPT_MONGOLIAN});
}

bool han(gunichar c) {
    return of_script(c, {G_UNICODE_SCRIPT_HAN});
}

// A sign that can be an emoji: Unicode has no kind of its own for them.
bool pictograph(gunichar c) {
    const GUnicodeType type = g_unichar_type(c);
    return type == G_UNICODE_OTHER_SYMBOL || (c >= 0x1F000 && c < 0x1FB00) ||
           (type == G_UNICODE_MATH_SYMBOL && c >= 0x2190 && c < 0x2C00) || c == 0x203C ||
           c == 0x2049 || c == 0x2139 || c == 0x3030;
}

bool in_emoji(gunichar c) {
    return pictograph(c) || c == 0xFE0F;
}

bool has_variants(gunichar c) {
    return han(c) || of_script(c, {G_UNICODE_SCRIPT_MYANMAR, G_UNICODE_SCRIPT_PHAGS_PA}) ||
           g_unichar_type(c) == G_UNICODE_MATH_SYMBOL || (c > 0x3000 && c < 0x3040) ||
           (c > 0xFF00 && c < 0xFF66);
}

bool telephone_key(gunichar c) {
    return (c >= '0' && c <= '9') || c == '#' || c == '*';
}

bool keycap(gunichar c) {
    return c == 0x20E3;
}

// One of `characters` is needed between two such neighbours.
struct Job {
    Range characters;
    bool (*before)(gunichar);
    bool (*behind)(gunichar);
};

constexpr Job kJobs[] = {
    {{0x200C, 0x200D}, joining, in_word}, // a Latin word can stand at either side
    {{0x200C, 0x200D}, in_word, joining},       {{0x200D, 0x200D}, in_emoji, pictograph},
    {{0xFE0E, 0xFE0F}, pictograph, anything},   {{0xFE0F, 0xFE0F}, telephone_key, keycap},
    {{0xFE00, 0xFE0D}, has_variants, anything}, {{0xE0100, 0xE01EF}, han, anything},
    {{0x180B, 0x180D}, mongolian, anything},    {{0x180F, 0x180F}, mongolian, anything},
    {{0x180E, 0x180E}, mongolian, mongolian},   {{0x200B, 0x200B}, unspaced, unspaced},
};

// The flag of a part of a country: a black flag, up to six letters and digits, and an end.
bool in_flag(const std::vector<gunichar>& text, std::size_t at) {
    constexpr gunichar kFlag = 0x1F3F4;
    constexpr gunichar kEnd = 0xE007F;
    constexpr std::size_t kMost = 7;
    const auto letter = [](gunichar c) {
        return (c >= 0xE0030 && c <= 0xE0039) || (c >= 0xE0061 && c <= 0xE007A);
    };
    std::size_t first = at;
    while (first > 0 && at - first < kMost && (letter(text[first]) || first == at)) {
        --first;
    }
    std::size_t end = first + 1;
    while (end < text.size() && letter(text[end])) {
        ++end;
    }
    return text[first] == kFlag && at <= end && end < text.size() && text[end] == kEnd &&
           end - first > 1 && end - first <= kMost;
}

} // namespace

std::vector<gunichar> characters_of(std::string_view text) {
    std::vector<gunichar> all;
    const char* const end = text.data() + text.size();
    for (const char* at = text.data(); at < end; at = g_utf8_next_char(at)) {
        all.push_back(g_utf8_get_char(at));
    }
    return all;
}

bool never_shown_raw(const std::vector<gunichar>& text, std::size_t at) {
    const gunichar c = text[at];
    if (c < 0xAD) {
        return g_unichar_iscntrl(c) != FALSE;
    }
    if (!is_hidden(c)) {
        return false;
    }
    const gunichar before = at > 0 ? text[at - 1] : 0;
    const gunichar behind = at + 1 < text.size() ? text[at + 1] : 0;
    const bool needed = std::any_of(std::begin(kJobs), std::end(kJobs), [&](const Job& job) {
        return c >= job.characters.first && c <= job.characters.last && job.before(before) &&
               job.behind(behind);
    });
    return !needed && !in_flag(text, at);
}

} // namespace vermilion
