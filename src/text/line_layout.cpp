// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Rows are filled letter by letter; the runs of each are then put in the order of the eye.

#include "text/line_layout.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

namespace vermilion {

namespace {

// Widths are sums of fractions: a tab this near to a stop, as a part of the way between two, is
// at it and goes on to the next.
constexpr double kAtStop = 0.001;

// Without a place to wrap for so many letters a piece is cut all the same: whole lines can be one
// word, and no system draws a hundred thousand letters for the sake of some.
constexpr std::size_t kMostUncut = 500;

double next_stop(double x, double tab) {
    return (std::floor(x / tab + kAtStop) + 1) * tab;
}

} // namespace

LineLayout::LineLayout(MeasuredLine line, const LineRoom& room) : line_(std::move(line)) {
    const std::size_t count = line_.letters.size();
    before_.assign(count + 1, 0);
    std::size_t first = 0;
    do {
        Row row;
        row.first = first;
        row.last = fill_row(first, room);
        order_row(row);
        stand_row(row, room);
        rows_.push_back(row);
        first = row.last;
    } while (first < count);
}

// As many letters as there is room for; gives the first one of the next row.
std::size_t LineLayout::fill_row(std::size_t first, const LineRoom& room) {
    const std::vector<Letter>& letters = line_.letters;
    std::size_t wrap = first; // the last place to wrap, when it is behind the first letter
    for (std::size_t i = first; i < letters.size(); ++i) {
        const Letter& letter = letters[i];
        const double x = before_[i] - before_[first];
        const double end = letter.tab ? next_stop(x, room.tab) : x + letter.width;
        if (room.wrap && i > first) {
            if (letter.may_wrap) {
                wrap = i;
            }
            if (!letter.blank && end > room.width) {
                return wrap > first ? wrap : i;
            }
        }
        before_[i + 1] = before_[first] + end;
    }
    return letters.size();
}

// The Unicode rules L1 (tabs, and the blanks before one or at the end of the row, go with the line)
// and L2 (from the highest level down, turn what stands together of at least that level).
void LineLayout::order_row(Row& row) {
    const int base = line_.right_to_left ? 1 : 0;
    row.runs = runs_.size();
    bool with_line = true;
    int highest = 0;
    for (std::size_t i = row.last; i-- > row.first;) {
        const Letter& letter = line_.letters[i];
        with_line = letter.tab || (with_line && letter.blank);
        const int level = with_line ? base : letter.level;
        if (runs_.size() > row.runs && runs_.back().level == level) {
            runs_.back().first = i;
        } else {
            runs_.push_back({i, i + 1, 0, level});
            highest = std::max(highest, level);
        }
    }
    const auto begin = runs_.begin() + static_cast<std::ptrdiff_t>(row.runs);
    std::reverse(begin, runs_.end());
    for (int level = highest; level > 0; --level) {
        const auto turned = [level](const Run& run) { return run.level >= level; };
        for (auto from = std::find_if(begin, runs_.end(), turned); from != runs_.end();) {
            const auto to = std::find_if_not(from, runs_.end(), turned);
            std::reverse(from, to);
            from = std::find_if(to, runs_.end(), turned);
        }
    }
    row.runs_end = runs_.size();
}

void LineLayout::stand_row(Row& row, const LineRoom& room) {
    if (line_.right_to_left) {
        std::size_t end = row.last;
        while (room.wrap && end > row.first && line_.letters[end - 1].blank) {
            --end;
        }
        const double hanging = before_[row.last] - before_[end];
        row.left = std::max(-hanging, room.width - width_of(row));
    }
    double x = row.left;
    for (std::size_t i = row.runs; i < row.runs_end; ++i) {
        runs_[i].x = x;
        x += width_of(runs_[i]);
    }
}

std::size_t LineLayout::letter_from(int place) const {
    const auto found =
        std::lower_bound(line_.letters.begin(), line_.letters.end(), place,
                         [](const Letter& letter, int at) { return letter.at < at; });
    return static_cast<std::size_t>(std::distance(line_.letters.begin(), found));
}

std::size_t LineLayout::letter_with(int place) const {
    const std::size_t letter = letter_from(place);
    const bool inside = letter > 0 && place < characters() && place_of(letter) > place;
    return inside ? letter - 1 : letter;
}

int LineLayout::place_of(std::size_t letter) const {
    return letter < line_.letters.size() ? line_.letters[letter].at : characters();
}

int LineLayout::row_of(int place) const {
    const auto behind =
        std::upper_bound(rows_.begin() + 1, rows_.end(), place,
                         [this](int at, const Row& row) { return at < place_of(row.first); });
    return static_cast<int>(std::distance(rows_.begin(), behind)) - 1;
}

int LineLayout::row_start(int row) const {
    return place_of(row_at(row).first);
}

int LineLayout::row_end(int row) const {
    return place_of(row_at(row).last);
}

double LineLayout::edge(const Run& run, std::size_t letter) const {
    const double along = before_[letter] - before_[run.first];
    return run.level % 2 == 0 ? run.x + along : run.x + width_of(run) - along;
}

double LineLayout::x_of(int place) const {
    const int at = row_of(place);
    const Row& row = row_at(at);
    const std::size_t letter = letter_with(place);
    for (std::size_t i = row.runs; i < row.runs_end; ++i) {
        if (letter >= runs_[i].first && letter < runs_[i].last) {
            return edge(runs_[i], letter);
        }
    }
    // Behind the last letter: on the side where the line goes on.
    return line_.right_to_left ? row.left : right(at);
}

int LineLayout::next(int place) const {
    return place_of(letter_from(place + 1));
}

int LineLayout::previous(int place) const {
    const std::size_t letter = letter_from(place);
    return letter > 0 ? place_of(letter - 1) : 0;
}

int LineLayout::beside(int place, int direction) const {
    const int at = row_of(place);
    const Row& here = row_at(at);
    const bool plain =
        here.runs_end == here.runs || (here.runs_end == here.runs + 1 &&
                                       (runs_[here.runs].level % 2 != 0) == line_.right_to_left);
    if (plain) { // in the order of the text, with the letters that have no width
        const int there = (direction > 0) != line_.right_to_left ? next(place) : previous(place);
        return there != place && row_of(there) == at ? there : -1;
    }
    // The nearest of the places that are drawn further on that side, one or two in each run.
    constexpr double kSame = 1e-6; // what a sum of fractions loses
    const double x = x_of(place);
    int best = -1;
    double distance = std::numeric_limits<double>::infinity();
    const auto look = [&](int there, double to) {
        const double away = (to - x) * direction;
        if (away > kSame && away < distance) {
            distance = away;
            best = there;
        }
    };
    for (std::size_t i = here.runs; i < here.runs_end; ++i) {
        const Run& run = runs_[i];
        const bool turned = run.level % 2 != 0;
        const double along = before_[run.first] + (turned ? run.x + width_of(run) - x : x - run.x);
        const auto from = before_.begin() + static_cast<std::ptrdiff_t>(run.first);
        const auto to = before_.begin() + static_cast<std::ptrdiff_t>(run.last);
        const bool on = (direction > 0) != turned;
        const auto near = on ? std::upper_bound(from, to, along + kSame)
                             : std::lower_bound(from, to, along - kSame);
        if (on ? near != to : near != from) {
            const auto letter =
                static_cast<std::size_t>(std::distance(before_.begin(), on ? near : near - 1));
            look(place_of(letter), edge(run, letter));
        }
    }
    if (here.last == line_.letters.size()) {
        look(characters(), x_of(characters()));
    }
    return best;
}

int LineLayout::place_at(int row, double x) const {
    const Row& here = row_at(row);
    int best = row_start(row);
    double distance = std::numeric_limits<double>::infinity();
    const auto look = [&](int place, double at) {
        const double away = std::abs(at - x);
        if (away < distance || (away == distance && place < best)) {
            distance = away;
            best = place;
        }
    };
    for (std::size_t i = here.runs; i < here.runs_end; ++i) {
        const Run& run = runs_[i];
        const double along = run.level % 2 == 0 ? x - run.x : run.x + width_of(run) - x;
        const auto from = before_.begin() + static_cast<std::ptrdiff_t>(run.first);
        const auto to = before_.begin() + static_cast<std::ptrdiff_t>(run.last);
        const auto next = std::lower_bound(from, to, *from + along);
        // The one at or behind the x, and the first of those that begin where the one before does.
        for (const auto near :
             {next, next == from ? from : std::lower_bound(from, next, next[-1])}) {
            if (near != to) {
                const auto letter = static_cast<std::size_t>(std::distance(before_.begin(), near));
                look(place_of(letter), edge(run, letter));
            }
        }
    }
    if (here.last == line_.letters.size()) {
        look(characters(), x_of(characters()));
    }
    return best;
}

std::vector<LineLayout::Stretch> LineLayout::stretches(int row, int from, int to) const {
    std::vector<Stretch> out;
    const Row& here = row_at(row);
    const std::size_t first = letter_from(from);
    const std::size_t last = letter_from(to);
    for (std::size_t i = here.runs; i < here.runs_end; ++i) {
        const Run& run = runs_[i];
        const std::size_t begin = std::max(first, run.first);
        const std::size_t end = std::min(last, run.last);
        if (begin >= end) {
            continue;
        }
        const double x = std::min(edge(run, begin), edge(run, end));
        const double width = before_[end] - before_[begin];
        // Runs that touch are one stretch, but for what a sum of fractions loses.
        if (!out.empty() && std::abs(out.back().x + out.back().width - x) < 1e-6) {
            out.back().width += width;
        } else {
            out.push_back({x, width});
        }
    }
    return out;
}

// Where a piece may begin that holds the letter: letters that are drawn together stay together.
std::size_t LineLayout::cut_before(const Run& run, std::size_t letter) const {
    const std::size_t least = letter > run.first + kMostUncut ? letter - kMostUncut : run.first;
    while (letter > least && !line_.letters[letter].may_wrap) {
        --letter;
    }
    return letter;
}

std::size_t LineLayout::cut_behind(const Run& run, std::size_t letter) const {
    const std::size_t most = std::min(run.last, letter + kMostUncut);
    while (letter < most && !line_.letters[letter].may_wrap) {
        ++letter;
    }
    return letter;
}

std::vector<LineLayout::Piece> LineLayout::pieces(int row, double from_x, double to_x) const {
    std::vector<Piece> out;
    const Row& here = row_at(row);
    for (std::size_t i = here.runs; i < here.runs_end; ++i) {
        const Run& run = runs_[i];
        const double width = width_of(run);
        if (run.x + width <= from_x || run.x >= to_x) {
            continue;
        }
        // The letters in view, counted along the run's own direction.
        const bool turned = run.level % 2 != 0;
        const double near = turned ? run.x + width - to_x : from_x - run.x;
        const double far = turned ? run.x + width - from_x : to_x - run.x;
        const double zero = before_[run.first];
        const auto begin = before_.begin() + static_cast<std::ptrdiff_t>(run.first);
        const auto end = before_.begin() + static_cast<std::ptrdiff_t>(run.last);
        const auto index = [this](std::vector<double>::const_iterator at) {
            return static_cast<std::size_t>(std::distance(before_.cbegin(), at));
        };
        const std::size_t in_view = index(std::upper_bound(begin, end, zero + near));
        std::size_t from = cut_before(run, std::max(in_view, run.first + 1) - 1);
        const std::size_t to = cut_behind(run, index(std::lower_bound(begin, end, zero + far)));
        const std::size_t already = out.size();
        while (from < to) {
            std::size_t stop = from;
            while (stop < to && !line_.letters[stop].tab) {
                ++stop;
            }
            if (stop > from) {
                const double x = std::min(edge(run, from), edge(run, stop));
                out.push_back({place_of(from), place_of(stop), x, turned});
            }
            from = stop + 1;
        }
        if (turned) {
            std::reverse(out.begin() + static_cast<std::ptrdiff_t>(already), out.end());
        }
    }
    return out;
}

} // namespace vermilion
