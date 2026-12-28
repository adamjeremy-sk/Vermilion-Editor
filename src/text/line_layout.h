// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Where the letters of one line stand: its rows on the screen, and the way between a place in the
// text and a place in the row.

#pragma once

#include <cstddef>
#include <memory>
#include <vector>

namespace vermilion {

// What is drawn between two places where the cursor may stand: one character, or several that
// belong together.
struct Letter {
    int at = 0;              // characters of the line before it
    float width = 0;         // a tab's is not looked at
    unsigned char level = 0; // of direction (Unicode, UAX 9): even to the right, odd to the left
    bool may_wrap = false;   // a new row may begin before it
    bool blank = false;      // a tab is one too
    bool tab = false;
};

// What the system found out about the line and needs to paint a part of it in the same way: a part
// by itself can come out in other fonts, which are wider or narrower. It is the system's own.
struct LineFonts;

// A line as the system measured it, which knows the fonts and the scripts.
struct MeasuredLine {
    std::vector<Letter> letters;            // in the order of the text
    int characters = 0;                     // without the line's end
    bool right_to_left = false;             // the line begins at the right
    std::shared_ptr<const LineFonts> fonts; // nothing when all of it is in the text's own font
};

// The room for a line.
struct LineRoom {
    double width = 0;
    double tab = 1; // from one tab stop to the next, above 0
    bool wrap = true;
};

// Places are characters from the start of the line, from 0 to characters(). The place where a new
// row begins belongs to that row. An x is counted from the left edge of the room. Blanks at the
// end of a wrapped row hang over its edge.
class LineLayout {
public:
    LineLayout(MeasuredLine line, const LineRoom& room);

    int characters() const { return line_.characters; }
    bool right_to_left() const { return line_.right_to_left; }
    const LineFonts* fonts() const { return line_.fonts.get(); }

    // At least one.
    int rows() const { return static_cast<int>(rows_.size()); }
    int row_of(int place) const;
    // The places of a row: from its start up to the start of the next one, or the line's end.
    int row_start(int row) const;
    int row_end(int row) const;
    // The edges of what stands in the row, with the blanks that hang over.
    double left(int row) const { return row_at(row).left; }
    double right(int row) const { return row_at(row).left + width_of(row_at(row)); }

    // Where the cursor is drawn at a place, in the row of that place.
    double x_of(int place) const;
    // The next place where the cursor may stand, and the one before; the line's end and start when
    // there is none.
    int next(int place) const;
    int previous(int place) const;
    // The place that the eye sees beside this one in its row, to the left for -1 or to the right
    // for 1; -1 at the row's edge.
    int beside(int place, int direction) const;
    // The place of the row whose cursor is drawn nearest to the x.
    int place_at(int row, double x) const;

    struct Stretch {
        double x = 0;
        double width = 0;
    };
    // What the text from `from` up to `to` covers of a row, from the left to the right: more than
    // one stretch where the direction changes.
    std::vector<Stretch> stretches(int row, int from, int to) const;

    // Text of one direction without a tab, to be painted at an x.
    struct Piece {
        int from = 0;
        int to = 0;
        double x = 0;
        bool right_to_left = false;
    };
    // What is to be painted of a row to fill it between two x, from the left to the right. A
    // piece is cut only where a row might begin, so that letters which are drawn together stay so,
    // or some hundred letters beyond the ends; it can reach over both.
    std::vector<Piece> pieces(int row, double from_x, double to_x) const;

private:
    // Letters of one direction that stand side by side.
    struct Run {
        std::size_t first = 0;
        std::size_t last = 0; // the one behind them
        double x = 0;
        int level = 0;
    };
    struct Row {
        std::size_t first = 0;
        std::size_t last = 0;
        std::size_t runs = 0; // the first of its runs, which are kept from the left to the right
        std::size_t runs_end = 0;
        double left = 0;
    };

    const Row& row_at(int row) const { return rows_[static_cast<std::size_t>(row)]; }
    double width_of(const Row& row) const { return before_[row.last] - before_[row.first]; }
    double width_of(const Run& run) const { return before_[run.last] - before_[run.first]; }
    // Where a letter begins, or where the run ends for the one behind it: on the right side of
    // letters that go to the left.
    double edge(const Run& run, std::size_t letter) const;
    // The first letter from this place on.
    std::size_t letter_from(int place) const;
    // The letter with the place in it.
    std::size_t letter_with(int place) const;
    int place_of(std::size_t letter) const;

    std::size_t fill_row(std::size_t first, const LineRoom& room);
    void order_row(Row& row);
    void stand_row(Row& row, const LineRoom& room);
    std::size_t cut_before(const Run& run, std::size_t letter) const;
    std::size_t cut_behind(const Run& run, std::size_t letter) const;

    MeasuredLine line_;
    std::vector<double> before_; // the widths of all letters before each one, and of all
    std::vector<Run> runs_;
    std::vector<Row> rows_;
};

} // namespace vermilion
