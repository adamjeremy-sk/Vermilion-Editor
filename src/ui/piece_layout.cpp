// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tells Pango what it cannot see in a part of a line: its fonts and its direction.

#include "ui/piece_layout.h"

#include <glib.h>

#include <algorithm>
#include <string>

namespace vermilion::ui {

namespace {

// The letters behind one of these go to the right, or to the left. It has no width.
constexpr std::string_view kToTheRight = "\u202D";
constexpr std::string_view kToTheLeft = "\u202E";
// Letters without a width, of either direction.
constexpr std::string_view kToTheRightToo = "\u200E";
constexpr std::string_view kToTheLeftToo = "\u200F";

bool is_ascii(std::string_view text) {
    return std::all_of(text.begin(), text.end(),
                       [](char c) { return static_cast<unsigned char>(c) < 0x80; });
}

void add_fonts(PangoAttrList* looks, std::string_view text, std::size_t skipped, int from,
               const LineFonts& fonts) {
    const char* const begin = text.data();
    const int characters = static_cast<int>(g_utf8_strlen(begin, static_cast<gssize>(text.size())));
    const char* at = begin;
    int place = 0; // of `at`, in characters of the text
    for (std::size_t i = 0; i < fonts.parts.size(); ++i) {
        const int first = std::max(fonts.parts[i].from - from, 0);
        const int last = i + 1 < fonts.parts.size()
                             ? std::min(fonts.parts[i + 1].from - from, characters)
                             : characters;
        if (last <= first) {
            continue;
        }
        const char* const start = g_utf8_offset_to_pointer(at, first - place);
        const char* const end = g_utf8_offset_to_pointer(start, last - first);
        PangoAttribute* font = pango_attr_font_desc_new(fonts.parts[i].font.get());
        font->start_index = static_cast<guint>(static_cast<std::size_t>(start - begin) + skipped);
        font->end_index = static_cast<guint>(static_cast<std::size_t>(end - begin) + skipped);
        pango_attr_list_insert(looks, font);
        at = end;
        place = last;
    }
}

} // namespace

gtkx::ObjectPtr<PangoLayout> piece_layout(PangoContext* context, std::string_view text, int from,
                                          bool right_to_left, PangoAttrList* looks,
                                          const LineFonts* fonts) {
    auto layout = gtkx::ObjectPtr<PangoLayout>::adopt(pango_layout_new(context));
    pango_layout_set_auto_dir(layout.get(), FALSE);
    pango_layout_set_single_paragraph_mode(layout.get(), TRUE);
    std::string_view turn;
    if (right_to_left) {
        turn = kToTheLeft;
    } else if (!is_ascii(text)) {
        turn = kToTheRight;
    }
    // Blanks at the end of a layout go to where its base direction ends, which is the context's:
    // that of the program's language. They stay behind their letters when something follows them.
    const bool rows_to_the_left = pango_context_get_base_dir(context) == PANGO_DIRECTION_RTL;
    std::string_view last;
    if (right_to_left != rows_to_the_left) {
        last = right_to_left ? kToTheLeftToo : kToTheRightToo;
    }
    const std::string all = std::string(turn).append(text).append(last);
    pango_layout_set_text(layout.get(), all.data(), static_cast<int>(all.size()));
    if (looks != nullptr || fonts != nullptr) {
        PangoAttrList* own = looks != nullptr ? pango_attr_list_copy(looks) : pango_attr_list_new();
        if (!turn.empty()) {
            pango_attr_list_update(own, 0, 0, static_cast<int>(turn.size()));
        }
        if (fonts != nullptr) {
            add_fonts(own, text, turn.size(), from, *fonts);
        }
        pango_layout_set_attributes(layout.get(), own);
        pango_attr_list_unref(own);
    }
    return layout;
}

} // namespace vermilion::ui
