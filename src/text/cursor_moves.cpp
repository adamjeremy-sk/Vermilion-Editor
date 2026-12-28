// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Finds the place beside, above or below the cursor by how the lines are laid out.

#include "text/cursor_moves.h"

#include <memory>

namespace vermilion {

void CursorMoves::to(int place, bool extend) {
    left_at_ = -1;
    text_.part_steps();
    text_.select({extend ? text_.selection().anchor : place, place});
}

int CursorMoves::from(int direction, bool extend) const {
    const TextSelection selection = text_.selection();
    if (extend) {
        return selection.cursor;
    }
    return direction < 0 ? selection.start() : selection.end();
}

// The place that the eye sees beside this one. At the edge of a row the next one follows, or the
// one before, as the line runs.
int CursorMoves::beside(int place, int direction) {
    const int number = text_.line_of(place);
    const int start = text_.line_start(number);
    const std::shared_ptr<const LineLayout> line = layout_.line(number);
    if (const int there = line->beside(place - start, direction); there >= 0) {
        return start + there;
    }
    const bool on = (direction > 0) != line->right_to_left();
    const TextLayout::Row here{number, line->row_of(place - start)};
    const TextLayout::Row there = layout_.moved(here, on ? 1 : -1);
    if (there.line == here.line && there.row == here.row) {
        return place;
    }
    const std::shared_ptr<const LineLayout> next = layout_.line(there.line);
    const bool from_left = on != next->right_to_left();
    return layout_.place_at(there,
                            from_left ? next->left(there.row) - 1 : next->right(there.row) + 1);
}

void CursorMoves::sideways(int direction, bool extend) {
    const TextSelection selection = text_.selection();
    if (selection.empty() || extend) {
        to(beside(selection.cursor, direction), extend);
        return;
    }
    // Within a row the edge that the eye sees there, else the one that comes first or last.
    const TextLayout::Row first = layout_.row_of(selection.start());
    const TextLayout::Row last = layout_.row_of(selection.end());
    const bool turned = first.line == last.line && first.row == last.row &&
                        layout_.x_of(selection.start()) > layout_.x_of(selection.end());
    to((direction < 0) != turned ? selection.start() : selection.end(), false);
}

void CursorMoves::by_rows(int rows, bool extend) {
    if (rows == 0) {
        return;
    }
    const int place = from(rows, extend);
    const bool goes_on = place == left_at_ && text_.number() == left_in_;
    const double x = goes_on ? x_ : layout_.x_of(place);
    const TextLayout::Row here = layout_.row_of(place);
    const TextLayout::Row there = layout_.moved(here, rows);
    if (there.line == here.line && there.row == here.row) {
        to(rows < 0 ? 0 : text_.characters(), extend);
    } else {
        to(layout_.place_at(there, x), extend);
    }
    x_ = x;
    left_at_ = text_.selection().cursor;
    left_in_ = text_.number();
}

void CursorMoves::to_row_start(bool extend) {
    const TextLayout::Row row = layout_.row_of(from(-1, extend));
    to(text_.line_start(row.line) + layout_.line(row.line)->row_start(row.row), extend);
}

// The place where a row is wrapped is drawn at the start of the next one: there it is the last
// place before it.
void CursorMoves::to_row_end(bool extend) {
    const TextLayout::Row row = layout_.row_of(from(1, extend));
    const std::shared_ptr<const LineLayout> line = layout_.line(row.line);
    const int end = line->row_end(row.row);
    const bool last = row.row + 1 == line->rows();
    to(text_.line_start(row.line) + (last ? end : line->previous(end)), extend);
}

} // namespace vermilion
