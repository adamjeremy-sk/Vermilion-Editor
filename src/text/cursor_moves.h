// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Where the keys take the cursor in a text that is laid out.

#pragma once

#include "text/own_text.h"
#include "text/text_layout.h"

namespace vermilion {

// `extend` moves the cursor and leaves the anchor (Shift). Without it a move begins at the end of
// the selection that lies in its direction. Main loop only.
class CursorMoves {
public:
    CursorMoves(OwnText& text, TextLayout& layout) : text_(text), layout_(layout) {}

    // As the eye sees it: -1 to the left, 1 to the right. Without `extend`, something selected is
    // left at its edge on that side.
    void sideways(int direction, bool extend);
    // So many rows down, or up when below 0; at the text's ends to its end or start. Several one
    // after the other keep to the x where the first began.
    void by_rows(int rows, bool extend);
    void to_row_start(bool extend);
    void to_row_end(bool extend);
    // To any place, for the mouse and for what works on the text alone.
    void to(int place, bool extend);

private:
    // Where a move in this direction begins.
    int from(int direction, bool extend) const;
    int beside(int place, int direction);

    OwnText& text_;
    TextLayout& layout_;
    // The x that by_rows() keeps to, while the cursor is where it left it.
    double x_ = 0;
    int left_at_ = -1;
    std::uint64_t left_in_ = 0; // that state of the text
};

} // namespace vermilion
