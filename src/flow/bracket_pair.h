// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The bracket at the cursor and the one that belongs to it.

#pragma once

#include <functional>
#include <optional>

#include "text/edited_text.h"

namespace vermilion {

struct BracketPair {
    int bracket = 0;
    int other = 0;

    bool operator==(const BracketPair& with) const {
        return bracket == with.bracket && other == with.other;
    }
};

// Finds the pair of the bracket behind `at` ("(", "[", "{", "<" or one that closes), or else of the
// one before it, in the same line. `kind` says of a character whether it is in a comment (1), a
// string (2), both or none (0): brackets in one belong to others of the same one. Nothing when
// there is none within kBracketReach characters.
std::optional<BracketPair> bracket_pair(const EditedText& text, int at,
                                        const std::function<int(int place)>& kind);
inline constexpr int kBracketReach = 10000;

} // namespace vermilion
