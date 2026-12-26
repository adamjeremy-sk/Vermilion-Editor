// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the one list of matches that every search goes by.

#include <gtest/gtest.h>

#include <random>
#include <string>
#include <vector>

#include "core/text_matches.h"

namespace {

using vermilion::find_text_matches;
using vermilion::SearchOptions;
using vermilion::TextMatch;
using vermilion::TextMatches;
using List = std::vector<TextMatch>;

SearchOptions plain(const std::string& text, bool match_case = false, bool whole_word = false) {
    return SearchOptions{text, match_case, whole_word, false};
}

SearchOptions regex_of(const std::string& text, bool whole_word = false) {
    return SearchOptions{text, true, whole_word, true};
}

List found(const SearchOptions& options, const std::string& text) {
    return find_text_matches(options, text, nullptr).found;
}

TEST(TextMatches, PlainTextIsFoundInOrderAndNeverOverlaps) {
    EXPECT_EQ(found(plain("ab"), "ab xAb\nAB"), (List{{0, 2}, {4, 6}, {7, 9}}));
    EXPECT_EQ(found(plain("ab", true), "ab xAb\nAB"), (List{{0, 2}}));
    EXPECT_EQ(found(plain(";;"), "one;;;;;two"), (List{{3, 5}, {5, 7}}));
    EXPECT_EQ(found(plain("a.*"), "a.* abc"), (List{{0, 3}}));
    EXPECT_EQ(found(plain("a\nb"), "\u00e4a\nb"), (List{{1, 4}}));
}

// The sharp s was found by a single s, and a letter without its accent (GUI-2, GUI-3).
TEST(TextMatches, ALetterIsItselfAndNoPartOfAnother) {
    EXPECT_EQ(found(plain("s"), "stra\u00dfe masse"), (List{{0, 1}, {9, 10}, {10, 11}}));
    EXPECT_EQ(found(plain("ss"), "stra\u00dfe masse"), (List{{9, 11}}));
    EXPECT_EQ(found(plain("u"), "fu\u0308r uns"), (List{{5, 6}}));
    EXPECT_EQ(found(plain("\u00fc"), "fu\u0308r f\u00dcr"), (List{{1, 3}, {6, 7}}));
    EXPECT_EQ(found(plain("u\u0308", true), "fu\u0308r f\u00fcr"), (List{{1, 3}, {6, 7}}));
    EXPECT_EQ(found(plain("\u2764"), "\u2764\uFE0F \u2764"), (List{{0, 1}, {3, 4}})); // a heart
}

TEST(TextMatches, AWholeWordHasNoLetterBesideIt) {
    EXPECT_EQ(found(plain("foo", false, true), "foo foobar _foo foo, xfoo"),
              (List{{0, 3}, {16, 19}}));
    EXPECT_EQ(found(plain("foo()", false, true), "foo() foo()x afoo()"), (List{{0, 5}}));
    EXPECT_EQ(found(plain("\u00e4", false, true), "\u00e4 b\u00e4"), (List{{0, 1}}));
    EXPECT_EQ(found(regex_of("foo|bar", true), "foobar foo"), (List{{7, 10}}));
}

TEST(TextMatches, PlacesWithoutACharacterAreNoMatchesButKnown) {
    const TextMatches places = find_text_matches(regex_of("^$"), "a\n\nb", nullptr);
    EXPECT_TRUE(places.found.empty());
    EXPECT_TRUE(places.places);
    EXPECT_FALSE(find_text_matches(regex_of("^$"), "abc\ndef", nullptr).places); // GUI-7
    EXPECT_EQ(found(regex_of("b*"), "abb"), (List{{1, 3}}));
}

TEST(TextMatches, ItSaysWhenItWasStoppedOrGaveUp) {
    const std::string many(5000, 'x');
    const TextMatches stopped = find_text_matches(plain("x"), many, [] { return true; });
    EXPECT_TRUE(stopped.stopped);
    EXPECT_EQ(stopped.found.size(), 1024u);
    const TextMatches costly =
        find_text_matches(regex_of("^(a+)+$|b"), "b\n" + std::string(100, 'a') + "!", nullptr);
    EXPECT_TRUE(costly.gave_up);
    EXPECT_EQ(costly.found, (List{{0, 1}}));
}

TEST(TextMatches, TheOnesBesideAPlace) {
    const List list{{2, 4}, {4, 6}, {9, 10}};
    EXPECT_EQ(vermilion::first_match_from(list, 0), (TextMatch{2, 4}));
    EXPECT_EQ(vermilion::first_match_from(list, 3), (TextMatch{4, 6}));
    EXPECT_EQ(vermilion::first_match_from(list, 10), std::nullopt);
    EXPECT_EQ(vermilion::last_match_before(list, 10), (TextMatch{9, 10}));
    EXPECT_EQ(vermilion::last_match_before(list, 5), (TextMatch{2, 4}));
    EXPECT_EQ(vermilion::last_match_before(list, 3), std::nullopt);
    EXPECT_EQ(vermilion::match_number(list, 4, 6), 2);
    EXPECT_EQ(vermilion::match_number(list, 4, 5), 0);
    EXPECT_EQ(vermilion::match_number(list, 11, 12), 0);
}

// Against a list that is made anew by marking each character.
TEST(TextMatches, AnEditMovesTheMatchesBehindItAndEndsThoseItTouches) {
    std::mt19937 random(7);
    for (int round = 0; round < 3000; ++round) {
        List list;
        for (int at = static_cast<int>(random() % 3); at < 30;
             at += static_cast<int>(random() % 4)) {
            const int end = at + 1 + static_cast<int>(random() % 4);
            list.push_back(TextMatch{at, end});
            at = end;
        }
        const int at = static_cast<int>(random() % 34);
        const int removed = static_cast<int>(random() % 6);
        const int added = static_cast<int>(random() % 4);
        List expected;
        for (const TextMatch& match : list) {
            if (match.end <= at) {
                expected.push_back(match);
            } else if (match.start >= at + removed) {
                expected.push_back(
                    TextMatch{match.start - removed + added, match.end - removed + added});
            }
        }
        vermilion::move_matches(list, at, removed, added);
        ASSERT_EQ(list, expected) << at << ' ' << removed << ' ' << added;
    }
}

TEST(TextMatches, MatchesInHiddenTextAreLeftOut) {
    List list{{0, 2}, {3, 5}, {5, 7}, {8, 9}, {12, 14}};
    vermilion::drop_matches_in(list, {{4, 6}, {9, 10}, {13, 20}});
    EXPECT_EQ(list, (List{{0, 2}, {8, 9}}));
}

} // namespace
