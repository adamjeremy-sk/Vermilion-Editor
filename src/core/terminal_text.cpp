// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Makes the control characters and the invalid bytes of a text visible before it is printed.

#include "core/terminal_text.h"

#include <glib.h>

#include <cstddef>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "core/hidden_characters.h"

namespace vermilion {

namespace {

// Appends a backslash, u and the four hex digits of c, or U and eight where four are too few.
void append_code(std::string& out, gunichar c) {
    char code[16];
    std::snprintf(code, sizeof code, c > 0xFFFF ? "\\U%08x" : "\\u%04x", static_cast<unsigned>(c));
    out += code;
}

// Appends a backslash, x and the two hex digits of byte.
void append_byte(std::string& out, unsigned char byte) {
    char code[8];
    std::snprintf(code, sizeof code, "\\x%02x", static_cast<unsigned>(byte));
    out += code;
}

} // namespace

std::string terminal_text(std::string_view text) {
    // The characters, and where each begins; a byte that belongs to none stands for itself.
    std::vector<gunichar> all;
    std::vector<std::size_t> starts;
    std::vector<bool> valid;
    for (std::size_t i = 0; i < text.size();) {
        const char* start = text.data() + i;
        // A NUL is a character here, which the check takes for the end of the text.
        const gunichar c =
            *start == '\0' ? 0
                           : g_utf8_get_char_validated(start, static_cast<gssize>(text.size() - i));
        const bool good = c != static_cast<gunichar>(-1) && c != static_cast<gunichar>(-2);
        all.push_back(good ? c : 0);
        starts.push_back(i);
        valid.push_back(good);
        i += good ? static_cast<std::size_t>(g_utf8_next_char(start) - start) : 1;
    }
    starts.push_back(text.size());
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (!valid[i]) {
            append_byte(out, static_cast<unsigned char>(text[starts[i]]));
        } else if (never_shown_raw(all, i)) {
            append_code(out, all[i]);
        } else {
            out += text.substr(starts[i], starts[i + 1] - starts[i]);
        }
    }
    return out;
}

} // namespace vermilion
