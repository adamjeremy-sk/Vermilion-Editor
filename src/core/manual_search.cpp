// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Implements the search in a manual page: matches and stepping.

#include "core/manual_search.h"

#include <glib.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/text_matches.h"

namespace vermilion {

std::vector<SearchMatch> find_matches(std::string_view text, const SearchOptions& options,
                                      bool* gave_up) {
    std::vector<SearchMatch> matches;
    TextMatches found;
    if (!text.empty() && search_enabled(options) && !pattern_error(options).has_value() &&
        options.text.find('\0') == std::string::npos &&
        g_utf8_validate(text.data(), static_cast<gssize>(text.size()), nullptr)) {
        std::size_t asked = 0; // once for every 1,024 matches
        found = find_text_matches(options, std::string(text),
                                  [&asked] { return ++asked >= kMaxMatches / 1024 + 1; });
    }
    if (gave_up != nullptr) {
        *gave_up = found.gave_up;
    }
    for (const TextMatch& match : found.found) {
        if (matches.size() == kMaxMatches) {
            break;
        }
        matches.push_back(
            {static_cast<std::size_t>(match.start), static_cast<std::size_t>(match.end)});
    }
    return matches;
}

std::optional<MatchStep> step_match(std::size_t count, std::optional<std::size_t> current,
                                    bool forward) {
    if (count == 0) {
        return std::nullopt;
    }
    if (!current.has_value() || *current >= count) {
        return MatchStep{forward ? 0 : count - 1, false};
    }
    if (forward) {
        return *current + 1 < count ? MatchStep{*current + 1, false} : MatchStep{0, true};
    }
    return *current > 0 ? MatchStep{*current - 1, false} : MatchStep{count - 1, true};
}

} // namespace vermilion
