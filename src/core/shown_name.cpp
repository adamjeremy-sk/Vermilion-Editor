// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// shown_basename(), shown_path() and breakable_text().

#include "core/shown_name.h"

#include <algorithm>
#include <glib.h>

namespace vermilion {

namespace {

constexpr int kLongWord = 40;

void append(std::string& out, gunichar character) {
    char bytes[6];
    out.append(bytes, static_cast<std::size_t>(g_unichar_to_utf8(character, bytes)));
}

// `text` is valid UTF-8.
std::string with_signs(const char* text) {
    constexpr gunichar kSigns = 0x2400; // the sign of U+0000; the others follow
    std::string out;
    gunichar before = 0;
    for (const char* at = text; *at != '\0'; at = g_utf8_next_char(at)) {
        const gunichar character = g_utf8_get_char(at);
        const bool hidden = never_shown_raw(character, before);
        before = character;
        if (character < 0x20) {
            append(out, kSigns + character);
        } else if (character == 0x7F) {
            append(out, 0x2421);
        } else if (hidden) {
            append(out, 0xFFFD);
        } else {
            append(out, character);
        }
    }
    return out;
}

} // namespace

bool never_shown_raw(gunichar character, gunichar before) {
    if (character < 0x7F) {
        return character < 0x20;
    }
    const auto within = [character](gunichar first, gunichar last) {
        return character >= first && character <= last;
    };
    const bool joins = within(0x200C, 0x200D) || within(0x180B, 0x180D) || character == 0x180F ||
                       within(0xFE00, 0xFE0F) || within(0xE0100, 0xE01EF);
    if (joins) {
        // The digits, # and * become the signs of a telephone's keys with it.
        const bool key =
            character == 0xFE0F && (g_unichar_isdigit(before) || before == '#' || before == '*');
        return before < 0x80 && !key;
    }
    return g_unichar_iscntrl(character) || within(0x2028, 0x202E) || within(0x200B, 0x200F) ||
           within(0x2060, 0x206F) || within(0xFFF0, 0xFFFB) || within(0xE0000, 0xE0FFF) ||
           within(0x1BCA0, 0x1BCA3) || within(0x1D173, 0x1D17A) || within(0x115F, 0x1160) ||
           within(0x17B4, 0x17B5) || character == 0x00AD || character == 0x034F ||
           character == 0x061C || character == 0x180E || character == 0x3164 ||
           character == 0xFEFF || character == 0xFFA0;
}

std::string shortened(std::string text) {
    if (text.size() <= kLongestShown ||
        !g_utf8_validate(text.data(), static_cast<gssize>(text.size()), nullptr)) {
        return text;
    }
    const glong length = g_utf8_strlen(text.data(), static_cast<gssize>(text.size()));
    constexpr glong kMost = kLongestShown;
    if (length <= kMost) {
        return text;
    }
    // The end tells the kind of the file and often what sets it apart.
    constexpr glong kEnd = kMost / 2;
    const char* begin = text.c_str();
    const char* from = g_utf8_offset_to_pointer(begin, kMost - 1 - kEnd);
    const char* to = g_utf8_offset_to_pointer(from, length - (kMost - 1));
    return std::string(begin, from) + "\u2026" + std::string(to, begin + text.size());
}

std::string shown_name(const std::string& name) {
    g_autofree char* valid = g_utf8_make_valid(name.c_str(), static_cast<gssize>(name.size()));
    return shortened(with_signs(valid));
}

std::string shown_basename(const std::string& path) {
    g_autofree char* name = g_filename_display_basename(path.c_str());
    return shortened(with_signs(name));
}

std::string shown_path(const std::string& path) {
    return shortened(shown_whole_path(path));
}

std::string shown_whole_path(const std::string& path) {
    g_autofree char* name = g_filename_display_name(path.c_str());
    return with_signs(name);
}

std::string short_words(std::string_view text) {
    std::string out;
    std::size_t start = 0;
    while (start < text.size()) {
        const std::size_t end = std::min(text.find_first_of(" \t\n", start), text.size());
        const std::string word(text.substr(start, end - start));
        const bool giant = g_utf8_strlen(word.c_str(), -1) > static_cast<glong>(2 * kLongestShown);
        out += giant ? shortened(word) : word;
        out += text.substr(end, 1);
        start = end + 1;
    }
    return out;
}

std::string breakable_text(std::string_view text) {
    if (!g_utf8_validate(text.data(), static_cast<gssize>(text.size()), nullptr)) {
        return std::string(text);
    }
    const std::string shown = short_words(text);
    text = shown;
    std::string out;
    gunichar before = 0;
    int run = 0; // characters since the last place where a line can end
    const char* end = text.data() + text.size();
    for (const char* at = text.data(); at < end; at = g_utf8_next_char(at)) {
        gunichar character = g_utf8_get_char(at);
        const bool hidden = never_shown_raw(character, before);
        before = character;
        if (character != '\n' && character != '\t' && hidden) {
            character = 0xFFFD;
        }
        if (g_unichar_isspace(character)) {
            append(out, character);
            run = 0;
            continue;
        }
        if (run >= kLongWord && !g_unichar_ismark(character)) {
            append(out, 0x200B);
            run = 0;
        }
        append(out, character);
        ++run;
    }
    return out;
}

} // namespace vermilion
