// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Follows the edits, measures what is asked for, guesses the rest.

#include "text/text_layout.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>
#include <utility>

namespace vermilion {

namespace {

constexpr std::size_t kMostLines = 400;         // measured ones that are kept: some screens full
constexpr std::int64_t kMostLetters = 16 << 20; // of all of them, some 320 MB: a view full of lines
// that are as long as the editor opens without a question. Too few, and each picture measures anew.
constexpr std::size_t kShort = 1024; // lengths that are counted in a list

// Tells `take` the line and the number of its characters, for the lines from `first` up to `last`.
template <typename Take>
void each_length(const TextState& text, int first, int last, const Take& take) {
    int line = first;
    int length = 0;
    text.read(text.line_start(first), text.line_start(last), [&](std::string_view part) {
        while (!part.empty()) {
            const std::size_t end = part.find('\n');
            const std::string_view piece = part.substr(0, end);
            length += static_cast<int>(std::count_if(piece.begin(), piece.end(), [](char byte) {
                return (static_cast<unsigned char>(byte) & 0xC0) != 0x80;
            }));
            if (end == std::string_view::npos) {
                break;
            }
            take(line++, length);
            length = 0;
            part.remove_prefix(end + 1);
        }
        return true;
    });
    if (line < last) { // the last of the text, which has no end
        take(line, length);
    }
}

} // namespace

void LineLengths::add(int length) {
    const auto at = static_cast<std::size_t>(length);
    if (at >= kShort) {
        ++long_[length];
        return;
    }
    if (at >= short_.size()) {
        short_.resize(at + 1);
    }
    ++short_[at];
}

void LineLengths::remove(int length) {
    const auto at = static_cast<std::size_t>(length);
    if (at < kShort) {
        --short_[at];
        while (!short_.empty() && short_.back() == 0) {
            short_.pop_back();
        }
    } else if (const auto found = long_.find(length); --found->second == 0) {
        long_.erase(found);
    }
}

int LineLengths::longest() const {
    return !long_.empty()    ? long_.rbegin()->first
           : !short_.empty() ? static_cast<int>(short_.size()) - 1
                             : 0;
}

TextLayout::TextLayout(OwnText& text, const LineRoom& room, Measure measure)
    : room_(room), measure_(std::move(measure)), changes_(text), seen_(text.state()),
      rows_(seen_.lines()) {
    measure_again();
    each_length(seen_, 0, rows_.lines(), [this](int, int length) { lengths_.add(length); });
}

void TextLayout::catch_up() {
    ChangedLines::Change change;
    if (!changes_.take(&change)) {
        return;
    }
    forget_unfinished(); // while the lines have the numbers from before
    seen_ = changes_.seen();
    const int first = change.first;
    const int gone = change.gone;
    const int come = change.come;
    each_length(change.before, first, first + gone,
                [this](int, int length) { lengths_.remove(length); });
    rows_.replace(first, gone, come);
    count_lines(first, first + come);
    const auto from = kept(first);
    auto to = kept(first + gone);
    to = kept_.erase(from, to);
    for (; to != kept_.end(); ++to) {
        to->line += come - gone;
    }
    if (widest_line_ >= first + gone) {
        widest_line_ += come - gone;
    } else if (widest_line_ >= first) {
        forget_widest();
    }
}

int TextLayout::guess(int characters) const {
    if (!room_.wrap || room_.width <= 0) {
        return 1;
    }
    const double rows = std::ceil(characters * letter_ / room_.width);
    return static_cast<int>(std::clamp(rows, 1.0, std::max(1.0, static_cast<double>(characters))));
}

void TextLayout::count_lines(int first, int last) {
    each_length(seen_, first, last, [this](int line, int length) {
        lengths_.add(length);
        if (const int rows = guess(length); rows != 1) {
            rows_.set(line, rows);
        }
    });
}

// For all lines, but those that are folded away.
void TextLayout::guess_rows() {
    if (!room_.wrap) {
        for (int line = 0; line < rows_.lines(); ++line) {
            if (rows_.rows_of(line) > 1) {
                rows_.set(line, 1);
            }
        }
        return;
    }
    each_length(seen_, 0, rows_.lines(), [this](int line, int length) {
        const int before = rows_.rows_of(line);
        if (const int rows = guess(length); before != 0 && rows != before) {
            rows_.set(line, rows);
        }
    });
}

void TextLayout::set_room(const LineRoom& room) {
    if (room.width == room_.width && room.tab == room_.tab && room.wrap == room_.wrap) {
        return;
    }
    catch_up();
    const bool as_wide = !room.wrap && !room_.wrap && room.tab == room_.tab;
    room_ = room;
    kept_.clear();
    if (as_wide) { // no line has other rows, or another width
        return;
    }
    forget_widest();
    guess_rows();
}

void TextLayout::measure_again() {
    catch_up();
    kept_.clear();
    forget_widest();
    // Letters of a text as people write it, blanks among them.
    const LineLayout some(measure_("The five boxing wizards jump quickly.", -1),
                          LineRoom{0, room_.tab, false});
    letter_ = (some.right(0) - some.left(0)) / std::max(1, some.characters());
    guess_rows();
}

void TextLayout::measure_again(int first, int last) {
    catch_up();
    kept_.erase(kept(first), kept(std::max(first, last)));
    if (widest_line_ >= first && widest_line_ < last) {
        forget_widest();
    }
}

int TextLayout::lines() {
    catch_up();
    return rows_.lines();
}

std::vector<TextLayout::Kept>::iterator TextLayout::kept(int line) {
    return std::lower_bound(kept_.begin(), kept_.end(), line,
                            [](const Kept& kept, int at) { return kept.line < at; });
}

std::shared_ptr<const LineLayout> TextLayout::line(int line) {
    catch_up();
    line = std::clamp(line, 0, rows_.lines() - 1);
    const auto found = kept(line);
    if (found == kept_.end() || found->line != line) {
        const int start = seen_.line_start(line);
        const bool last = line + 1 == rows_.lines();
        const int end = last ? seen_.characters() : seen_.line_start(line + 1) - 1;
        std::string letters = seen_.piece(start, end);
        if (unfinished_.characters > 0 && unfinished_.line == line) {
            letters.insert(seen_.piece(start, unfinished_.at).size(), unfinished_.letters);
        }
        auto layout = std::make_shared<const LineLayout>(measure_(letters, line), room_);
        if (const int rows = rows_.rows_of(line); rows != 0 && rows != layout->rows()) {
            rows_.set(line, layout->rows());
        }
        note_width(line, *layout);
        // Looked for anew: who measures may have called measure_again().
        kept_.insert(kept(line), Kept{line, ++used_, layout});
        drop_some();
        return layout;
    }
    found->used = ++used_;
    return found->layout;
}

// Those that were not asked for the longest go, all but the newest.
void TextLayout::drop_some() {
    const auto letters = [this] {
        std::int64_t sum = 0;
        for (const Kept& one : kept_) {
            sum += one.layout->characters();
        }
        return sum;
    };
    while (kept_.size() > 1 && (kept_.size() > kMostLines || letters() > kMostLetters)) {
        kept_.erase(std::min_element(kept_.begin(), kept_.end(),
                                     [](const Kept& a, const Kept& b) { return a.used < b.used; }));
    }
}

void TextLayout::hide(int first, int last) {
    catch_up();
    rows_.set(first, last, 0);
    folds_ = folds_ || first < last;
}

void TextLayout::show(int first, int last) {
    catch_up();
    if (!room_.wrap) { // each has one row, whatever it holds
        rows_.set(first, last, 1);
        return;
    }
    each_length(seen_, first, last, [this](int line, int length) {
        if (rows_.rows_of(line) == 0) {
            const auto found = kept(line);
            const bool known = found != kept_.end() && found->line == line;
            rows_.set(line, known ? found->layout->rows() : guess(length));
        }
    });
}

bool TextLayout::hidden(int line) {
    catch_up();
    return rows_.rows_of(line) == 0;
}

std::int64_t TextLayout::rows() {
    catch_up();
    return rows_.rows();
}

std::int64_t TextLayout::rows_above(int line) {
    catch_up();
    return rows_.rows_above(line);
}

// Of those that are kept another one is the widest then.
void TextLayout::forget_widest() {
    widest_line_ = -1;
    widest_ = 0;
    for (const Kept& one : kept_) {
        note_width(one.line, *one.layout);
    }
}

void TextLayout::note_width(int line, const LineLayout& layout) {
    if (!room_.wrap && layout.right(0) - layout.left(0) > widest_) {
        widest_ = layout.right(0) - layout.left(0);
        widest_line_ = line;
    }
}

double TextLayout::widest() {
    catch_up();
    return std::max(lengths_.longest() * letter_, widest_);
}

TextLayout::Row TextLayout::at(std::int64_t row) {
    catch_up();
    Row found = rows_.at(row);
    found.row = std::min(found.row, line(found.line)->rows() - 1);
    return found;
}

// The next line on that side that is not folded away, or -1. A fold may have a million lines: they
// are passed over by their rows.
int TextLayout::beside(int line, int step) const {
    const int next = line + step;
    if (next < 0 || next >= rows_.lines()) {
        return -1;
    }
    if (rows_.rows_of(next) != 0) {
        return next;
    }
    const std::int64_t row =
        step > 0 ? rows_.rows_above(next) : rows_.rows_above(line) - 1; // the first, or the last
    return row >= 0 && row < rows_.rows() ? rows_.at(row).line : -1;
}

TextLayout::Row TextLayout::moved(Row from, int rows) {
    catch_up();
    int count = line(from.line)->rows();
    from.row = std::clamp(from.row, 0, count - 1);
    while (rows > 0) {
        const int here = std::min(rows, count - 1 - from.row);
        from.row += here;
        rows -= here;
        const int next = rows > 0 ? beside(from.line, 1) : -1;
        if (next < 0) {
            break;
        }
        from = {next, 0};
        --rows;
        count = line(next)->rows();
    }
    while (rows < 0) {
        const int here = std::min(-rows, from.row);
        from.row -= here;
        rows += here;
        const int next = rows < 0 ? beside(from.line, -1) : -1;
        if (next < 0) {
            break;
        }
        from = {next, line(next)->rows() - 1};
        ++rows;
    }
    return from;
}

TextLayout::Row TextLayout::row_of(int place) {
    catch_up();
    const int at = seen_.line_of(place);
    return {at, line(at)->row_of(shown(at, place - seen_.line_start(at)))};
}

double TextLayout::x_of(int place) {
    catch_up();
    const int at = seen_.line_of(place);
    return line(at)->x_of(shown(at, place - seen_.line_start(at)));
}

int TextLayout::shown(int line, int place) const {
    const bool behind = unfinished_.characters > 0 && unfinished_.line == line &&
                        place > unfinished_.at - seen_.line_start(line);
    return behind ? place + unfinished_.characters : place;
}

int TextLayout::place_at(Row row, double x) {
    const std::shared_ptr<const LineLayout> here = line(row.line);
    return finished(row.line, here->place_at(std::clamp(row.row, 0, here->rows() - 1), x));
}

int TextLayout::start_of(Row row) {
    return finished(row.line, line(row.line)->row_start(row.row));
}

// The text's place for one that line() counts; those among the unfinished letters are where these
// stand.
int TextLayout::finished(int line, int shown) const {
    const int place = seen_.line_start(line) + shown;
    if (unfinished_.characters == 0 || unfinished_.line != line || place <= unfinished_.at) {
        return place;
    }
    return std::max(unfinished_.at, place - unfinished_.characters);
}

void TextLayout::forget_unfinished() {
    if (unfinished_.characters > 0) {
        const auto found = kept(unfinished_.line);
        if (found != kept_.end() && found->line == unfinished_.line) {
            kept_.erase(found);
        }
        const bool widest = widest_line_ == unfinished_.line;
        unfinished_ = {};
        if (widest) {
            forget_widest();
        }
    }
}

void TextLayout::set_unfinished(int at, std::string letters) {
    catch_up();
    forget_unfinished();
    if (letters.empty()) {
        return;
    }
    at = std::clamp(at, 0, seen_.characters());
    const int line = seen_.line_of(at);
    const auto count =
        static_cast<int>(std::count_if(letters.begin(), letters.end(), [](char byte) {
            return (static_cast<unsigned char>(byte) & 0xC0) != 0x80;
        }));
    unfinished_ = {at, line, count, std::move(letters)};
    measure_again(line, line + 1);
}

const TextLayout::Unfinished& TextLayout::unfinished() {
    catch_up();
    return unfinished_;
}

TextLayout::Spot TextLayout::spot_in_unfinished(int characters) {
    catch_up();
    const int line_number = unfinished_.line;
    const int place = unfinished_.at - seen_.line_start(line_number) +
                      std::clamp(characters, 0, unfinished_.characters);
    const std::shared_ptr<const LineLayout> here = line(line_number);
    return {{line_number, here->row_of(place)}, here->x_of(place)};
}

} // namespace vermilion
