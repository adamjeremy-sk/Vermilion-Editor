// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Finds the lines of a text.

#include "core/text_lines.h"

namespace vermilion {

std::vector<std::size_t> line_starts(std::string_view text) {
    std::vector<std::size_t> starts{0};
    for (std::size_t at = text.find('\n'); at != std::string_view::npos;
         at = text.find('\n', at + 1)) {
        starts.push_back(at + 1);
    }
    if (starts.back() != text.size()) {
        starts.push_back(text.size());
    }
    return starts;
}

std::string_view lines_of(std::string_view text, const std::vector<std::size_t>& starts,
                          std::size_t begin, std::size_t end) {
    return text.substr(starts[begin], starts[end] - starts[begin]);
}

std::uint64_t longest_line(std::string_view text) {
    std::uint64_t best = 0;
    std::uint64_t current = 0;
    for (const char c : text) {
        if (c == '\n') {
            if (current > best) {
                best = current;
            }
            current = 0;
            continue;
        }
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) {
            ++current;
        }
    }
    if (current > best) {
        best = current;
    }
    return best;
}

} // namespace vermilion
