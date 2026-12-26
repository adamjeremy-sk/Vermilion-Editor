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
    for (const char* at = text; *at != '\0'; at = g_utf8_next_char(at)) {
        const gunichar character = g_utf8_get_char(at);
        if (character < 0x20) {
            append(out, kSigns + character);
        } else if (character == 0x7F) {
            append(out, 0x2421);
        } else if (never_shown_raw(character)) {
            append(out, 0xFFFD);
        } else {
            append(out, character);
        }
    }
    return out;
}

} // namespace

bool never_shown_raw(gunichar character) {
    return g_unichar_iscntrl(character) || character == 0x2028 || character == 0x2029 ||
           character == 0x061C || character == 0x200E || character == 0x200F ||
           (character >= 0x202A && character <= 0x202E) ||
           (character >= 0x2066 && character <= 0x2069);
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
    int run = 0; // characters since the last place where a line can end
    const char* end = text.data() + text.size();
    for (const char* at = text.data(); at < end; at = g_utf8_next_char(at)) {
        gunichar character = g_utf8_get_char(at);
        if (character != '\n' && character != '\t' && never_shown_raw(character)) {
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
