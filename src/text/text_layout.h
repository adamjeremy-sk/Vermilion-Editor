// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Where everything in a text stands: the rows of all its lines, for a view that shows some of them.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "text/changed_lines.h"
#include "text/line_layout.h"
#include "text/line_rows.h"
#include "text/own_text.h"

namespace vermilion {

// How many lines there are of each length, and so which is the longest.
class LineLengths {
public:
    void add(int length);
    void remove(int length); // one that was added
    int longest() const;     // 0 without a line

private:
    std::vector<int> short_; // by length
    std::map<int, int> long_;
};

// Only lines that somebody asks for are measured, and some hundred are kept; how many rows the
// others take is guessed from their length. So a guess above the view can be put right at any
// time: a view keeps the line and row at its top, not how far from the start it is, and nothing in
// it jumps. It follows the edits of the text by itself, and must not outlive it. Main loop only.
class TextLayout {
public:
    // Measures one line, without its end. The line -1 is none of the text's: a sample, to know how
    // wide letters are.
    using Measure = std::function<MeasuredLine(std::string_view text, int line)>;

    TextLayout(OwnText& text, const LineRoom& room, Measure measure);

    TextLayout(const TextLayout&) = delete;
    TextLayout& operator=(const TextLayout&) = delete;

    const LineRoom& room() const { return room_; }
    void set_room(const LineRoom& room);
    // The font is another one, or something else that all widths depend on.
    void measure_again();
    // How the lines from `first` up to `last` look has changed: bold letters are wider.
    void measure_again(int first, int last);

    int lines();
    std::shared_ptr<const LineLayout> line(int line);

    // Lines that are folded away have no row. What comes in the place of one is shown.
    void hide(int first, int last);
    void show(int first, int last);
    bool hidden(int line);
    // False as long as nothing was ever folded away.
    bool has_folds() const { return folds_; }

    // Of all lines, and above a line; guessed for what was not measured.
    std::int64_t rows();
    std::int64_t rows_above(int line);
    // The width that no line goes beyond when nothing is wrapped: guessed as well. A line that was
    // measured once is counted as it is, so that nothing jumps back when it goes out of view.
    double widest();

    using Row = LineRows::Place; // a line, and a row of that line
    // What is at a row counted from the top; the nearer end for one outside.
    Row at(std::int64_t row);
    // So many rows further down, or up; every line between is measured. The first or the last row
    // of the text when there are no more.
    Row moved(Row from, int rows);

    Row row_of(int place);
    double x_of(int place);
    int place_at(Row row, double x);
    // The first place of a row.
    int start_of(Row row);

    // Letters that an input method is still putting together stand at a place of the text without
    // being in it: what comes behind them makes room. line() has them, and counts them; all places
    // that are asked for or given here are the text's own. The next edit takes them away, as does
    // an empty `letters`. They hold no line break.
    void set_unfinished(int at, std::string letters);
    struct Unfinished {
        int at = 0;
        int line = 0;
        int characters = 0; // 0: there are none
        std::string letters;
    };
    const Unfinished& unfinished();
    // Where the cursor stands behind so many of them.
    struct Spot {
        Row row;
        double x = 0;
    };
    Spot spot_in_unfinished(int characters);

private:
    struct Kept {
        int line = 0;
        std::uint64_t used = 0;
        std::shared_ptr<const LineLayout> layout;
    };

    void catch_up();
    int guess(int characters) const;
    void count_lines(int first, int last); // adds their lengths and guesses their rows
    void guess_rows();
    void forget_widest();
    void note_width(int line, const LineLayout& layout);
    int beside(int line, int step) const;
    std::vector<Kept>::iterator kept(int line);
    void drop_some();
    void forget_unfinished();
    // From a place of the text's line to the one that line() counts, and back to the text's.
    int shown(int line, int place) const;
    int finished(int line, int shown) const;

    LineRoom room_;
    Measure measure_;
    ChangedLines changes_;
    TextState seen_; // what the rest is about
    LineRows rows_;
    LineLengths lengths_;
    std::vector<Kept> kept_; // in the order of the lines
    std::uint64_t used_ = 0;
    double letter_ = 0; // how wide one is, more or less
    Unfinished unfinished_;
    bool folds_ = false;
    // The widest line that was measured, though it is kept no longer; -1 for none.
    int widest_line_ = -1;
    double widest_ = 0;
};

} // namespace vermilion
