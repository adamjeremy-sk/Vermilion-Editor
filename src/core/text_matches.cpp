// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Collects the matches of a text and looks them up.

#include "core/text_matches.h"

#include <algorithm>
#include <utility>

#include "core/pattern_walk.h"

namespace vermilion {

TextMatches find_text_matches(const SearchOptions& options, std::string text,
                              const std::function<bool()>& stop) {
    constexpr unsigned kLookEvery = 1024;
    TextMatches result;
    PatternWalk walk(options, std::move(text), 0);
    walk.ask(stop);
    for (unsigned count = 1; walk.next(); ++count) {
        if (walk.start() == walk.end()) {
            result.places = true;
        } else {
            result.found.push_back(TextMatch{walk.start(), walk.end()});
        }
        if (count % kLookEvery == 0 && stop && stop()) {
            result.stopped = true;
            break;
        }
    }
    result.stopped = result.stopped || walk.stopped();
    result.gave_up = walk.gave_up();
    return result;
}

std::optional<TextMatch> first_match_from(const std::vector<TextMatch>& matches, int at) {
    const auto next =
        std::lower_bound(matches.begin(), matches.end(), at,
                         [](const TextMatch& match, int place) { return match.start < place; });
    return next == matches.end() ? std::nullopt : std::optional<TextMatch>(*next);
}

std::optional<TextMatch> last_match_before(const std::vector<TextMatch>& matches, int at) {
    const auto behind =
        std::upper_bound(matches.begin(), matches.end(), at,
                         [](int place, const TextMatch& match) { return place < match.end; });
    return behind == matches.begin() ? std::nullopt : std::optional<TextMatch>(*(behind - 1));
}

int match_number(const std::vector<TextMatch>& matches, int start, int end) {
    const auto here =
        std::lower_bound(matches.begin(), matches.end(), start,
                         [](const TextMatch& match, int place) { return match.start < place; });
    const bool same = here != matches.end() && *here == TextMatch{start, end};
    return same ? static_cast<int>(here - matches.begin()) + 1 : 0;
}

void move_matches(std::vector<TextMatch>& matches, int at, int removed, int added) {
    auto keep =
        std::upper_bound(matches.begin(), matches.end(), at,
                         [](int place, const TextMatch& match) { return place < match.end; });
    for (auto next = keep; next != matches.end(); ++next) {
        if (next->start < at + removed || next->start < at) {
            continue;
        }
        *keep++ = TextMatch{next->start - removed + added, next->end - removed + added};
    }
    matches.erase(keep, matches.end());
}

void drop_matches_in(std::vector<TextMatch>& matches, const std::vector<TextMatch>& ranges) {
    if (ranges.empty()) {
        return;
    }
    auto range = ranges.begin();
    const auto gone = [&range, &ranges](const TextMatch& match) {
        while (range != ranges.end() && range->end <= match.start) {
            ++range;
        }
        return range != ranges.end() && range->start < match.end;
    };
    matches.erase(std::remove_if(matches.begin(), matches.end(), gone), matches.end());
}

} // namespace vermilion
