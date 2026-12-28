// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// select_misspelt(): the next or previous misspelt word from the cursor, selected and shown.

#include "ui/spell_commands.h"

#include <optional>

#include "ui/view_place.h"

namespace vermilion::ui {

bool select_misspelt(GtkTextView* view, const SpellAdapter& adapter, bool forward) {
    EditedText& text = *adapter.text();
    const std::optional<PlaceRange> word = adapter.next_misspelt(text.selection().cursor, forward);
    if (!word.has_value()) {
        return false;
    }
    text.select(forward ? TextSelection{word->from, word->to}
                        : TextSelection{word->to, word->from});
    show_cursor(view);
    return true;
}

} // namespace vermilion::ui
