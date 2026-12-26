// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The words of a text: how many there are, and which ones can finish a word that is being typed.
//
// What a word is depends on what is asked, on purpose:
// - Counting (WordCounter): what stands between blanks, as `wc -w` counts, and each character of
//   Chinese and Japanese, which are written without blanks.
// - Completing (words_of): a run of letters, digits and underscores that begins with no digit.
// - Spelling (core/spell_words.h): letters alone, without what no dictionary knows.
// - "Whole word" in a search (core/search_options.h): no letter, digit or underscore beside it.
// - Compare (core/changed_words.h): a run of letters, digits and underscores, and every other
//   character by itself.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace vermilion {

struct TextCount {
    std::uint64_t words = 0;
    std::uint64_t characters = 0; // blanks and line breaks too
    std::uint64_t lines = 0;      // an empty one at the end, behind the last line break, is none
};

inline bool operator==(const TextCount& a, const TextCount& b) {
    return a.words == b.words && a.characters == b.characters && a.lines == b.lines;
}

// Counts a text that comes in pieces, each of whole characters in UTF-8.
class WordCounter {
public:
    void add(std::string_view text);
    TextCount count() const;

private:
    enum class Before { Blank, Word, Ideograph };
    Before before_ = Before::Blank;
    std::uint64_t words_ = 0;
    std::uint64_t characters_ = 0;
    std::uint64_t line_breaks_ = 0;
    bool line_begun_ = false;
};

// A letter, a digit, an underscore or an accent of any script: what the words are made of that
// complete a word being typed.
bool is_word_part(char32_t character);

// The words of a text, each once: with their small letters, by which they are sorted.
struct ListedWord {
    std::string small;
    std::string word;
};
using WordsOfText = std::vector<ListedWord>;
inline constexpr int kShortestWord = 3;
inline constexpr int kLongestWordOffered = 100;

// The words of `text` (UTF-8) that have from kShortestWord to kLongestWordOffered characters.
// `stop` (may be empty) is asked now and then, and ends it.
WordsOfText words_of(std::string_view text, const std::function<bool()>& stop);

// The words that begin with `begun`, whatever the capitals, at most `most`: first those that begin
// with it exactly, each part in alphabetical order. `begun` itself is none of them.
std::vector<std::string> words_beginning(const std::vector<const WordsOfText*>& lists,
                                         const std::string& begun, std::size_t most);

} // namespace vermilion
