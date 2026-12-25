// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// shown_basename(), shown_path() and breakable_text().

#include "core/shown_name.h"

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
        } else if (g_unichar_iscntrl(character) || character == 0x2028 || character == 0x2029) {
            append(out, 0xFFFD);
        } else {
            append(out, character);
        }
    }
    return out;
}

} // namespace

std::string shown_basename(const std::string& path) {
    g_autofree char* name = g_filename_display_basename(path.c_str());
    return with_signs(name);
}

std::string shown_path(const std::string& path) {
    g_autofree char* name = g_filename_display_name(path.c_str());
    return with_signs(name);
}

std::string breakable_text(std::string_view text) {
    if (!g_utf8_validate(text.data(), static_cast<gssize>(text.size()), nullptr)) {
        return std::string(text);
    }
    std::string out;
    int run = 0; // characters since the last place where a line can end
    const char* end = text.data() + text.size();
    for (const char* at = text.data(); at < end; at = g_utf8_next_char(at)) {
        const gunichar character = g_utf8_get_char(at);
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
