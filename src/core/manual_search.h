// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Search in the text of a manual page: the matches of a search and stepping from match to match.

#pragma once

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

#include "core/search_options.h"

namespace vermilion {

// The most matches of one page that are reported; the rest are ignored.
inline constexpr std::size_t kMaxMatches = 10000;

// A match: the characters from `begin` up to but not including `end` (offsets in characters, the
// unit of ManualText and of GtkTextBuffer, not bytes); never empty.
struct SearchMatch {
    std::size_t begin = 0;
    std::size_t end = 0;
};

inline bool operator==(const SearchMatch& a, const SearchMatch& b) {
    return a.begin == b.begin && a.end == b.end;
}

// All matches of `options` in `text`, in order, none overlapping, at most
// kMaxMatches, as find_text_matches() (core/text_matches.h) finds them. Nothing is found when the
// search text is empty or holds a NUL byte, when `text` is empty or no
// valid UTF-8, or when pattern_error(options)
// has a value. When `gave_up` is not null it is set: true when the search stopped because the
// pattern needed too much work on the text; the matches found before the stop are kept.
std::vector<SearchMatch> find_matches(std::string_view text, const SearchOptions& options,
                                      bool* gave_up = nullptr);

// The match to go to after the one at `current`: a place in a list of `count` matches.
struct MatchStep {
    std::size_t index = 0;
    bool wrapped = false; // the step went past the last match (forward) or the first (backward)
};

// Steps forward or backward from the match numbered `current` (counted from 0) in a list of
// `count` matches. Nothing when `count` is 0. Without a current match (`current` empty, or not
// below `count`) the step goes to the first match (forward) or the last (backward) and is not
// wrapped. Forward from the last match wraps to 0, backward from 0 wraps to count - 1.
std::optional<MatchStep> step_match(std::size_t count, std::optional<std::size_t> current,
                                    bool forward);

} // namespace vermilion
