// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests that many ranges stay around their characters: compared with a text in which each
// character says itself which range it is in.

#include "text/text_ranges.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <random>
#include <vector>

namespace {

using vermilion::PlaceRange;
using vermilion::TextRanges;
using Ranges = std::vector<PlaceRange>;

Ranges all_of(const TextRanges& ranges) {
    Ranges all;
    for (auto range = ranges.ending_after(0); range.has_value();
         range = ranges.ending_after(range->to)) {
        all.push_back(*range);
    }
    return all;
}

// For each character the number of its range, or 0.
struct Marked {
    std::vector<int> of;
    int next = 1;

    auto at(int place) { return of.begin() + place; }

    void change(int place, int removed, int added) {
        of.erase(at(place), at(place + removed));
        const bool inside = place > 0 && static_cast<std::size_t>(place) < of.size() &&
                            of[static_cast<std::size_t>(place)] != 0 &&
                            *at(place - 1) == *at(place);
        of.insert(at(place), static_cast<std::size_t>(added), inside ? *at(place) : 0);
    }

    // What is left of a range on both sides of what is taken out of it is two.
    void remove(int from, int to) {
        if (from == to) {
            return;
        }
        const int size = static_cast<int>(of.size());
        if (from > 0 && to < size && *at(from - 1) != 0 && *at(from - 1) == *at(to)) {
            std::replace(at(to), of.end(), int{*at(to)}, next);
            ++next;
        }
        std::fill(at(from), at(to), 0);
    }

    void put(const PlaceRange& range) { std::fill(at(range.from), at(range.to), next++); }

    void cover(int from, int to) {
        remove(from, to);
        while (from > 0 && *at(from - 1) != 0 && (from == 1 || *at(from - 1) == *at(from - 2))) {
            --from;
        }
        if (from > 0 && *at(from - 1) != 0) {
            --from;
        }
        const int size = static_cast<int>(of.size());
        const int behind = to < size ? *at(to) : 0;
        while (behind != 0 && to < size && *at(to) == behind) {
            ++to;
        }
        put({from, to});
    }

    Ranges all() const {
        Ranges found;
        for (int i = 0; i < static_cast<int>(of.size()); ++i) {
            const int mark = of[static_cast<std::size_t>(i)];
            if (mark == 0) {
                continue;
            }
            if (!found.empty() && found.back().to == i &&
                of[static_cast<std::size_t>(i) - 1] == mark) {
                ++found.back().to;
            } else {
                found.push_back({i, i + 1});
            }
        }
        return found;
    }
};

TEST(TextRangesTest, AnyChangesLeaveTheRangesAroundTheirCharacters) {
    for (unsigned seed = 0; seed < 300; ++seed) {
        std::mt19937 random(seed);
        const auto upto = [&random](int most) {
            return static_cast<int>(random() % static_cast<unsigned>(most + 1));
        };
        Marked marked;
        marked.of.assign(static_cast<std::size_t>(upto(60)), 0);
        TextRanges ranges(static_cast<int>(marked.of.size()));
        for (int step = 0; step < 200; ++step) {
            const int size = static_cast<int>(marked.of.size());
            const int from = upto(size);
            const int to = from + upto(std::min(size - from, 12));
            const int what = upto(9);
            if (what < 5) {
                const int added = upto(size > 80 ? 2 : 8);
                ranges.changing(from, to - from, added);
                marked.change(from, to - from, added);
            } else if (what == 5) {
                ranges.remove(from, to);
                marked.remove(from, to);
            } else if (what == 6) {
                ranges.cover(from, to);
                if (from < to) {
                    marked.cover(from, to);
                }
            } else {
                Ranges put;
                for (int at = from + upto(2); at < to; at += upto(2)) {
                    const int end = std::min(at + 1 + upto(3), to);
                    put.push_back({at, end});
                    at = end;
                }
                ranges.put(from, to, put);
                marked.remove(from, to);
                for (const PlaceRange& range : put) {
                    marked.put(range);
                }
            }
            const Ranges wanted = marked.all();
            ASSERT_EQ(all_of(ranges), wanted) << "seed " << seed << ", step " << step;
            ASSERT_EQ(ranges.size(), wanted.size());
            const int place = upto(static_cast<int>(marked.of.size()));
            const auto after = std::find_if(wanted.begin(), wanted.end(),
                                            [place](PlaceRange range) { return range.to > place; });
            const auto before =
                std::find_if(wanted.rbegin(), wanted.rend(),
                             [place](PlaceRange range) { return range.from < place; });
            ASSERT_EQ(ranges.ending_after(place),
                      after != wanted.end() ? std::optional(*after) : std::nullopt);
            ASSERT_EQ(ranges.starting_before(place),
                      before != wanted.rend() ? std::optional(*before) : std::nullopt);
        }
    }
}

TEST(TextRangesTest, TypingInsideARangeBelongsToItAndAtItsEndsNot) {
    TextRanges ranges(20);
    ranges.put(0, 20, {{5, 10}});
    ranges.changing(5, 0, 1);
    ranges.changing(11, 0, 1);
    EXPECT_EQ(all_of(ranges), (Ranges{{6, 11}}));
    ranges.changing(8, 0, 2);
    EXPECT_EQ(all_of(ranges), (Ranges{{6, 13}}));
    ranges.changing(0, 24, 0);
    EXPECT_TRUE(ranges.empty());
}

} // namespace
