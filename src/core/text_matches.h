// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// All matches of a search in a text, and the ones next to a place in it.

#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/search_options.h"

namespace vermilion {

// A match: its characters [start, end), counted from the start of the text.
struct TextMatch {
    int start = 0;
    int end = 0;
};

inline bool operator==(const TextMatch& a, const TextMatch& b) {
    return a.start == b.start && a.end == b.end;
}

struct TextMatches {
    std::vector<TextMatch> found; // in order, never overlapping, none without a character
    bool places = false;          // the pattern matches places without a character too (`^`)
    bool gave_up = false;         // it needed too much work (PCRE2's limits): there may be more
    bool stopped = false;         // `stop` said so: there may be more
};

// The one answer to "where are the matches": Find, the count, the highlights, Replace and Replace
// All go by it, so that they never disagree. They are the matches of PatternWalk, from the top.
// `options` has no pattern_error(); `text` is valid UTF-8. `stop` (may be empty) is asked now and
// then.
TextMatches find_text_matches(const SearchOptions& options, std::string text,
                              const std::function<bool()>& stop);

// The first match that starts at `at` or behind it, and the last one that ends at `at` or before.
std::optional<TextMatch> first_match_from(const std::vector<TextMatch>& matches, int at);
std::optional<TextMatch> last_match_before(const std::vector<TextMatch>& matches, int at);

// The number of the match that is exactly [start, end), counted from 1; 0 when none is.
int match_number(const std::vector<TextMatch>& matches, int start, int end);

// The matches after an edit that put `added` characters in the place of `removed` ones at `at`: the
// ones behind it move, and those that it touches inside go.
void move_matches(std::vector<TextMatch>& matches, int at, int removed, int added);

// Leaves out the matches that touch one of `ranges` (in order, not overlapping): hidden text.
void drop_matches_in(std::vector<TextMatch>& matches, const std::vector<TextMatch>& ranges);

} // namespace vermilion
