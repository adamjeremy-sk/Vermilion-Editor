// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Counts brackets from the one at the cursor on.

#include "flow/bracket_pair.h"

#include <algorithm>
#include <string>
#include <string_view>

namespace vermilion {

namespace {

constexpr std::string_view kPairs = "(){}[]<>";

// One byte for each character: what is no bracket needs not be told apart.
std::string plain(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (const char byte : text) {
        if ((static_cast<unsigned char>(byte) & 0xC0) != 0x80) {
            out += static_cast<unsigned char>(byte) < 0x80 ? byte : ' ';
        }
    }
    return out;
}

std::optional<int> other_of(const EditedText& text, int bracket,
                            const std::function<int(int)>& kind) {
    const std::string own = text.piece(bracket, bracket + 1);
    const std::size_t which = own.size() == 1 ? kPairs.find(own[0]) : std::string_view::npos;
    if (which == std::string_view::npos) {
        return std::nullopt;
    }
    const bool on = which % 2 == 0;
    const char wanted = kPairs[which ^ 1U];
    const int inside = kind(bracket);
    const int from = on ? bracket + 1 : std::max(0, bracket - kBracketReach);
    const std::string around =
        plain(text.piece(from, on ? std::min(text.characters(), from + kBracketReach) : bracket));
    const auto count = static_cast<int>(around.size());
    int open = 0;
    for (int i = 0; i < count; ++i) {
        const int at = on ? i : count - 1 - i;
        const char c = around[static_cast<std::size_t>(at)];
        const bool counts = c == wanted || c == own[0];
        if (!counts && inside == 0) {
            continue;
        }
        const int here = kind(from + at);
        if ((here & inside) != inside) {
            return std::nullopt; // out of the comment or the string that the bracket stands in
        }
        if (!counts || here != inside) {
            continue;
        }
        if (c == wanted && open-- == 0) {
            return from + at;
        }
        open += c == own[0] ? 1 : 0;
    }
    return std::nullopt;
}

} // namespace

std::optional<BracketPair> bracket_pair(const EditedText& text, int at,
                                        const std::function<int(int)>& kind) {
    if (const auto other = other_of(text, at, kind)) {
        return BracketPair{at, *other};
    }
    if (at > 0 && !text.starts_line(at)) {
        if (const auto other = other_of(text, at - 1, kind)) {
            return BracketPair{at - 1, *other};
        }
    }
    return std::nullopt;
}

} // namespace vermilion
