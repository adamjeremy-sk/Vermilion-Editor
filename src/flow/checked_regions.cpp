// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Goes along the lines and leaves out what is not to be checked.

#include "flow/checked_regions.h"

#include <algorithm>
#include <cstddef>
#include <string>

#include "core/language.h"

namespace vermilion {

namespace {

int characters_in(const char* from, std::size_t bytes) {
    return static_cast<int>(std::count_if(from, from + bytes, [](char byte) {
        return (static_cast<unsigned char>(byte) & 0xC0) != 0x80;
    }));
}

// A stretch inside one line: turns bytes of the line into places of the text, going forward.
class LineStretch {
public:
    LineStretch(const EditedText& text, int line, int from, int to)
        : first_(static_cast<int>(text.piece(text.line_start(line), from).size())), place_(from),
          bytes_(text.piece(from, to)) {}

    int first() const { return first_; }
    int last() const { return first_ + static_cast<int>(bytes_.size()); }

    // The place of the `byte` of the line, or the nearest in the stretch; no byte before one that
    // was asked for.
    int place_of(int byte) {
        const auto to = static_cast<std::size_t>(
            std::clamp(byte - first_, static_cast<int>(at_), static_cast<int>(bytes_.size())));
        place_ += characters_in(bytes_.data() + at_, to - at_);
        at_ = to;
        return place_;
    }

private:
    int first_;
    int place_;
    std::string bytes_;
    std::size_t at_ = 0;
};

} // namespace

std::vector<CharRange>
checked_regions(const EditedText& text, int from, int to,
                const std::function<const std::vector<LineLooks::Classes>&(int)>& classes) {
    std::vector<CharRange> regions;
    int open = from; // what is checked and not in `regions` yet begins here
    const auto add = [&](int end) {
        if (end > open) {
            regions.push_back(
                {static_cast<std::size_t>(open - from), static_cast<std::size_t>(end - from)});
        }
    };
    const int last = text.line_of(to);
    int at = from;
    for (int line = text.line_of(from); line <= last; ++line) {
        const int next = line < last ? text.line_start(line + 1) : to;
        const std::vector<LineLooks::Classes>& parts = classes(line);
        if (!parts.empty()) {
            // A long line comes in many pieces, each with a few of its parts.
            LineStretch stretch(text, line, at, next);
            auto part = std::upper_bound(
                parts.begin(), parts.end(), stretch.first(),
                [](int byte, const LineLooks::Classes& one) { return byte < one.end; });
            for (; part != parts.end() && part->start < stretch.last(); ++part) {
                if ((part->classes & kClassNoSpellCheck) != 0) {
                    add(stretch.place_of(part->start));
                    open = std::max(open, stretch.place_of(part->end));
                }
            }
        }
        at = next;
    }
    add(to);
    return regions;
}

} // namespace vermilion
