// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Asks Pango about each character of a line.

#include "ui/pango_words.h"

#include <gtk/gtk.h>

#include "flow/text_words.h"

namespace vermilion::ui {

std::vector<std::uint8_t> pango_word_breaks(std::string_view line) {
    const int bytes = static_cast<int>(line.size());
    std::vector<PangoLogAttr> found(static_cast<std::size_t>(g_utf8_strlen(line.data(), bytes)) +
                                    1);
    pango_get_log_attrs(line.data(), bytes, -1, gtk_get_default_language(), found.data(),
                        static_cast<int>(found.size()));
    std::vector<std::uint8_t> breaks;
    breaks.reserve(found.size());
    for (const PangoLogAttr& place : found) {
        breaks.push_back(static_cast<std::uint8_t>((place.is_cursor_position ? kCursorStop : 0) |
                                                   (place.is_word_start ? kWordStart : 0) |
                                                   (place.is_word_end ? kWordEnd : 0)));
    }
    return breaks;
}

bool pango_backspace_parts_letter(std::string_view text, std::size_t from) {
    const int bytes = static_cast<int>(text.size());
    std::vector<PangoLogAttr> found(static_cast<std::size_t>(g_utf8_strlen(text.data(), bytes)) +
                                    1);
    pango_get_log_attrs(text.data(), bytes, -1, gtk_get_default_language(), found.data(),
                        static_cast<int>(found.size()));
    // Pango says it of the place behind the letters.
    return from < text.size() && found.back().backspace_deletes_character != 0;
}

} // namespace vermilion::ui
