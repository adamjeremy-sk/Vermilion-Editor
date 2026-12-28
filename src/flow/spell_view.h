// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What spell checking asks of the place where a text is shown.

#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "core/spell_piece.h"
#include "core/spell_words.h"
#include "text/text_ranges.h"

namespace vermilion {

// The view of one text (text/edited_text.h), with what its colours know of it. Places are those of
// the text. Main loop only.
class SpellView {
public:
    virtual ~SpellView() = default;

    // The lines in view, whole.
    virtual PlaceRange in_view() const = 0;

    // Reads on until it is known, as far as `place`, what is a comment or a string and what is
    // code: for `limit_us` at most. Whether it is known.
    virtual bool read_to(int place, std::int64_t limit_us) = 0;
    // What from `from` up to `to`, which has been read, is to be checked: counted from `from`, in
    // order.
    virtual std::vector<CharRange> checked_regions(int from, int to) = 0;
    // By which rules a word is one in this language.
    virtual SpellRules rules() const = 0;

    // Underlines these from now on, whatever becomes of them; they are borrowed. Null: none.
    virtual void underline(const TextRanges* misspelt) = 0;
    // Draws again: the ranges are others.
    virtual void draw() = 0;

    // What to run once the text has another language, and for lines (from the first up to the
    // second) that are something else than before because of an edit further up. Null: nothing.
    virtual void listen(std::function<void()> language, std::function<void(int, int)> reread) = 0;
};

} // namespace vermilion
