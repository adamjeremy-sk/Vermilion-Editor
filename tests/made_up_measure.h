// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A measure of lines that is made up, for tests without fonts: a small letter is 10 wide and goes
// to the right, a capital 10 and to the left, a digit 4, '^' joins the letter before it.

#pragma once

#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>

#include "text/line_layout.h"

namespace vermilion::test {

inline bool capital(char c) {
    return std::isupper(static_cast<unsigned char>(c)) != 0;
}

// Levels: a capital is turned; a digit between capitals goes to the right within them; a blank
// is turned when both its neighbours are.
inline MeasuredLine measured(std::string_view text, bool right_to_left = false) {
    MeasuredLine out;
    out.characters = static_cast<int>(text.size());
    out.right_to_left = right_to_left;
    const int base = right_to_left ? 1 : 0;
    char strong = right_to_left ? 'A' : 'a';
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '^' && !out.letters.empty()) {
            continue;
        }
        Letter letter;
        letter.at = static_cast<int>(i);
        letter.tab = c == '\t';
        letter.blank = c == ' ' || letter.tab;
        letter.may_wrap = i > 0 && !letter.blank && (text[i - 1] == ' ' || text[i - 1] == '\t');
        letter.width = std::isdigit(static_cast<unsigned char>(c)) != 0 ? 4 : 10;
        const std::size_t next = text.find_first_not_of(" \t", i);
        const bool turned_next =
            next == std::string_view::npos ? right_to_left : capital(text[next]);
        if (letter.blank) {
            letter.level = static_cast<unsigned char>(
                capital(strong) == turned_next ? (turned_next ? 1 : base + base % 2) : base);
        } else if (letter.width == 4) {
            letter.level = static_cast<unsigned char>(capital(strong) ? 2 : base + base % 2);
        } else {
            strong = c;
            letter.level = static_cast<unsigned char>(capital(c) ? 1 : base + base % 2);
        }
        out.letters.push_back(letter);
    }
    return out;
}

} // namespace vermilion::test
