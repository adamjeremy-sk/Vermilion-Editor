// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Reads a text line by line for the places of its words.

#include "flow/text_words.h"

#include <glib.h>

#include <algorithm>
#include <utility>

namespace vermilion {

TextWords::TextWords(EditedText& text, WordBreaks breaks, std::function<bool(int)> hidden)
    : text_(text), word_breaks_(std::move(breaks)), hidden_(std::move(hidden)),
      changes_(text.listen([this](int, int, int) {
          if (held_) {
              lines_.fill(Line{});
              held_ = false;
          }
      })) {}

TextWords::Line& TextWords::line_at(int at) {
    for (Line& line : lines_) {
        if (at >= line.from && (at < line.to || (line.last && at == line.to))) {
            return line;
        }
    }
    held_ = true;
    Line& line = lines_[next_];
    next_ = (next_ + 1) % lines_.size();
    const int number = text_.line_of(at);
    line.from = text_.line_start(number);
    line.to = text_.line_start(number + 1);
    line.last = line.to == text_.characters() && text_.line_of(line.to) == number;
    line.bytes = text_.piece(line.from, line.to);
    line.characters.clear();
    line.characters.reserve(static_cast<std::size_t>(line.to - line.from));
    const char* const end = line.bytes.data() + line.bytes.size();
    for (const char* c = line.bytes.data(); c < end; c = g_utf8_next_char(c)) {
        line.characters.push_back(g_utf8_get_char(c));
    }
    line.breaks.clear();
    return line;
}

const std::vector<std::uint8_t>& TextWords::breaks_of(Line& line) {
    if (line.breaks.empty()) {
        line.breaks = word_breaks_(line.bytes);
        line.breaks.resize(line.characters.size() + 1);
    }
    return line.breaks;
}

std::uint8_t TextWords::breaks_at(int at) {
    Line& line = line_at(at);
    return breaks_of(line)[static_cast<std::size_t>(at - line.from)];
}

char32_t TextWords::character(int at) {
    const Line& line = line_at(at);
    return at < line.to ? line.characters[static_cast<std::size_t>(at - line.from)] : 0;
}

bool TextWords::blank(int at) {
    return g_unichar_isspace(character(at)) != FALSE;
}

bool TextWords::inside_word(int at) {
    Line& line = line_at(at);
    const std::vector<std::uint8_t>& breaks = breaks_of(line);
    for (int place = at - line.from; place >= 0; --place) {
        const std::uint8_t here = breaks[static_cast<std::size_t>(place)];
        if ((here & (kWordStart | kWordEnd)) != 0) {
            return (here & kWordStart) != 0;
        }
    }
    return false;
}

bool TextWords::forward_to(std::uint8_t what, int* at) {
    for (int from = *at + 1;;) {
        Line& line = line_at(from - 1);
        const std::vector<std::uint8_t>& breaks = breaks_of(line);
        const auto found = std::find_if(breaks.begin() + (from - line.from), breaks.end(),
                                        [what](std::uint8_t here) { return (here & what) != 0; });
        if (found != breaks.end()) {
            *at = line.from + static_cast<int>(found - breaks.begin());
            return *at != text_.characters();
        }
        if (line.last || line.to == text_.characters()) {
            return false;
        }
        from = line.to + 1;
    }
}

bool TextWords::backward_to(std::uint8_t what, int* at) {
    Line* line = &line_at(*at);
    for (int first = *at - 1;; line = &line_at(first)) {
        const std::vector<std::uint8_t>& breaks = breaks_of(*line);
        for (int place = first; place >= line->from; --place) {
            if ((breaks[static_cast<std::size_t>(place - line->from)] & what) != 0) {
                *at = place;
                return true;
            }
        }
        if (line->from == 0) {
            return false;
        }
        first = line->from - 1; // the end of the line before
    }
}

bool TextWords::forward_visible(std::uint8_t what, int* at) {
    int place = *at;
    while (forward_to(what, &place)) {
        if (in_view(place)) {
            *at = place;
            return true;
        }
    }
    if (place == text_.characters()) {
        *at = place;
    }
    return false;
}

bool TextWords::backward_visible(std::uint8_t what, int* at) {
    for (int place = *at; backward_to(what, &place);) {
        if (in_view(place)) {
            *at = place;
            return true;
        }
    }
    return false;
}

bool TextWords::find(char32_t character, int* at, int limit) {
    for (int from = *at; from < limit;) {
        const Line& line = line_at(from);
        const auto begin = line.characters.begin();
        const auto stop = begin + (std::min(line.to, limit) - line.from);
        for (auto found = begin + (from - line.from);
             (found = std::find(found, stop, character)) != stop; ++found) {
            const int place = line.from + static_cast<int>(found - begin);
            if (in_view(place)) {
                *at = place + 1;
                return true;
            }
        }
        from = line.to;
    }
    return false;
}

bool TextWords::find_back(char32_t character, int* at, int limit) {
    for (int to = *at; to > limit;) {
        const Line& line = line_at(to - 1);
        for (int place = to - 1; place >= std::max(line.from, limit); --place) {
            if (line.characters[static_cast<std::size_t>(place - line.from)] == character &&
                in_view(place)) {
                *at = place;
                return true;
            }
        }
        to = line.from;
    }
    return false;
}

} // namespace vermilion
