// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The rules of a buffer's language, and the regions between its parts that are not to be checked.

#include "ui/spell_regions.h"

#include <algorithm>
#include <string>
#include <vector>

#include "ui/gtkx/string.h"
#include "ui/text_colours.h"

namespace vermilion::ui {

namespace {

// A stretch inside one line: turns bytes of the line into characters of the text, going forward.
class LineStretch {
public:
    LineStretch(const GtkTextIter& start, const GtkTextIter& end)
        : text_(gtkx::take_string(gtk_text_iter_get_slice(&start, &end))),
          first_(gtk_text_iter_get_line_index(&start)), offset_(gtk_text_iter_get_offset(&start)) {}

    int first() const { return first_; }
    int last() const { return first_ + static_cast<int>(text_.size()); }

    // The character at `byte`, or the nearest in the stretch; no byte before one that was asked
    // for.
    int offset_of(int byte) {
        const auto to = static_cast<std::size_t>(
            std::clamp(byte - first_, static_cast<int>(at_), static_cast<int>(text_.size())));
        offset_ +=
            static_cast<int>(g_utf8_strlen(text_.data() + at_, static_cast<gssize>(to - at_)));
        at_ = to;
        return offset_;
    }

private:
    std::string text_;
    int first_;
    int offset_;
    std::size_t at_ = 0;
};

} // namespace

SpellRules spell_rules_of(GtkTextBuffer* buffer) {
    const LanguageInfo* language = TextColours::of(buffer).language();
    return language != nullptr && (language->section == "Source" || language->section == "Script")
               ? SpellRules::Code
               : SpellRules::Text;
}

std::vector<CharRange> checked_regions(GtkTextBuffer* buffer, const GtkTextIter& start,
                                       const GtkTextIter& end) {
    std::vector<CharRange> regions;
    const int first = gtk_text_iter_get_offset(&start);
    const int last = gtk_text_iter_get_offset(&end);
    int from = first; // what is checked and not in `regions` yet begins here
    const auto add = [&](int to) {
        if (to > from) {
            regions.push_back(CharRange{static_cast<std::size_t>(from - first),
                                        static_cast<std::size_t>(to - first)});
        }
    };
    TextColours& colours = TextColours::of(buffer);
    const int last_line = colours.reads() ? gtk_text_iter_get_line(&end) : -1;
    GtkTextIter at = start;
    for (int line = gtk_text_iter_get_line(&start); line <= last_line; ++line) {
        GtkTextIter next = end;
        if (line < last_line) {
            gtk_text_buffer_get_iter_at_line(buffer, &next, line + 1);
        }
        LineStretch stretch(at, next);
        // A long line comes in many pieces, each with a few of its parts.
        const std::vector<LineLooks::Classes>& parts = colours.classes_of(line);
        auto part = std::upper_bound(
            parts.begin(), parts.end(), stretch.first(),
            [](int byte, const LineLooks::Classes& one) { return byte < one.end; });
        for (; part != parts.end() && part->start < stretch.last(); ++part) {
            if ((part->classes & kClassNoSpellCheck) != 0) {
                add(stretch.offset_of(part->start));
                from = std::max(from, stretch.offset_of(part->end));
            }
        }
        at = next;
    }
    add(last);
    return regions;
}

} // namespace vermilion::ui
