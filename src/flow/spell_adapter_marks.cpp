// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// SpellAdapter's marks: the misspelt word at a place, the next one, and a word's marks taken away.

#include "flow/spell_adapter.h"

#include <glib.h>

#include <algorithm>
#include <limits>
#include <string>

#include "core/spell_word_list.h"

namespace vermilion {

// The marks of `word` go at once (as the list accepts it: Hello for hello); a piece on its way
// was asked with the old words, so its result is dropped and it is checked again.
void SpellAdapter::forget_word(const std::string& word) {
    if (!on_) {
        return;
    }
    ++generation_;
    WordList one;
    one.add(word);
    // The text is asked for in pieces with many of the words: there can be hundreds of thousands.
    PlaceRange held; // what `text` has
    std::string text;
    const char* at = nullptr; // in `text`, at the character `place`
    int place = 0;
    for (std::optional<PlaceRange> next = misspelt_.ending_after(0); next.has_value();
         next = misspelt_.ending_after(next->to)) {
        if (next->to > held.to) {
            held = {next->from,
                    std::max(next->to, std::min(next->from + kPieceChars, text_->characters()))};
            text = text_->piece(held.from, held.to);
            at = text.c_str();
            place = held.from;
        }
        const char* const begin = g_utf8_offset_to_pointer(at, next->from - place);
        at = g_utf8_offset_to_pointer(begin, next->to - next->from);
        place = next->to;
        if (one.accepts(std::string(begin, at))) {
            misspelt_.remove(next->from, next->to);
        }
    }
    view_->draw();
    schedule(0);
}

std::optional<PlaceRange> SpellAdapter::misspelt_at(int at) const {
    const std::optional<PlaceRange> inside = misspelt_.ending_after(at);
    if (inside.has_value() && inside->from <= at) {
        return inside;
    }
    const std::optional<PlaceRange> before = misspelt_.starting_before(at);
    return before.has_value() && before->to == at ? before : std::nullopt;
}

std::optional<PlaceRange> SpellAdapter::next_misspelt(int from, bool forward) const {
    if (const std::optional<PlaceRange> word = misspelt_at(from)) {
        from = forward ? word->to : word->from; // past the word the search starts in
    }
    if (forward) {
        const std::optional<PlaceRange> next = misspelt_.ending_after(from);
        return next.has_value() ? next : misspelt_.ending_after(0);
    }
    const std::optional<PlaceRange> next = misspelt_.starting_before(from);
    return next.has_value() ? next : misspelt_.starting_before(std::numeric_limits<int>::max());
}

} // namespace vermilion
