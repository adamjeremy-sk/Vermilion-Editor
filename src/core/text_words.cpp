// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Counts words and collects them.

#include "core/text_words.h"

#include <glib.h>

#include <algorithm>
#include <set>
#include <tuple>
#include <unordered_set>
#include <utility>

namespace vermilion {

namespace {

// Chinese and Japanese characters, each a word of its own.
bool is_ideograph(gunichar c) {
    if (c < 0x2E80) {
        return false;
    }
    switch (g_unichar_get_script(c)) {
    case G_UNICODE_SCRIPT_HAN:
    case G_UNICODE_SCRIPT_HIRAGANA:
    case G_UNICODE_SCRIPT_KATAKANA:
    case G_UNICODE_SCRIPT_BOPOMOFO:
        return true;
    default:
        return false;
    }
}

// The signs between them, such as the ideographic full stop and comma: no words.
bool is_ideographic_sign(gunichar c) {
    return (c >= 0x3001 && c <= 0x303F) || c == 0x30FB || c == 0x30FC ||
           (c >= 0xFF00 && c <= 0xFFEF && g_unichar_ispunct(c));
}

std::string lowered(const std::string& text) {
    g_autofree char* down = g_utf8_strdown(text.c_str(), static_cast<gssize>(text.size()));
    return down;
}

bool begins_with(const std::string& text, const std::string& begin) {
    return text.compare(0, begin.size(), begin) == 0;
}

} // namespace

void WordCounter::add(std::string_view text) {
    const char* end = text.data() + text.size();
    for (const char* at = text.data(); at < end; at = g_utf8_next_char(at)) {
        const gunichar c = g_utf8_get_char(at);
        ++characters_;
        line_begun_ = c != '\n';
        line_breaks_ += c == '\n' ? 1 : 0;
        if (g_unichar_isspace(c) || c == 0x0B || c == 0x85) {
            before_ = Before::Blank;
        } else if (is_ideograph(c)) {
            ++words_;
            before_ = Before::Ideograph;
        } else if (is_ideographic_sign(c) ||
                   (before_ == Before::Ideograph && !g_unichar_isalnum(c))) {
            before_ = before_ == Before::Word ? Before::Blank : before_;
        } else if (before_ != Before::Word) {
            ++words_;
            before_ = Before::Word;
        }
    }
}

TextCount WordCounter::count() const {
    return TextCount{words_, characters_, line_breaks_ + (line_begun_ ? 1 : 0)};
}

bool is_word_part(char32_t character) {
    return character == '_' || g_unichar_isalnum(character) || g_unichar_ismark(character);
}

WordsOfText words_of(std::string_view text, const std::function<bool()>& stop) {
    std::unordered_set<std::string_view> words;
    constexpr unsigned kAskEvery = 65536;
    unsigned seen = 0;
    const char* end = text.data() + text.size();
    const char* start = nullptr; // of the word that `at` is in
    int length = 0;
    const auto take = [&words, &start, &length](const char* behind) {
        if (start != nullptr && length >= kShortestWord && length <= kLongestWordOffered &&
            !g_unichar_isdigit(g_utf8_get_char(start))) {
            words.emplace(start, static_cast<std::size_t>(behind - start));
        }
        start = nullptr;
        length = 0;
    };
    for (const char* at = text.data(); at < end; at = g_utf8_next_char(at)) {
        if (++seen % kAskEvery == 0 && stop && stop()) {
            return {};
        }
        if (is_word_part(g_utf8_get_char(at))) {
            start = start != nullptr ? start : at;
            ++length;
        } else {
            take(at);
        }
    }
    take(end);
    WordsOfText list;
    list.reserve(words.size());
    for (const std::string_view word : words) {
        list.push_back(ListedWord{lowered(std::string(word)), std::string(word)});
    }
    std::sort(list.begin(), list.end(), [](const ListedWord& a, const ListedWord& b) {
        return std::tie(a.small, a.word) < std::tie(b.small, b.word);
    });
    return list;
}

std::vector<std::string> words_beginning(const std::vector<const WordsOfText*>& lists,
                                         const std::string& begun, std::size_t most) {
    const std::string wanted = lowered(begun);
    std::set<std::pair<std::string, std::string>> exact; // by their small letters
    std::set<std::pair<std::string, std::string>> others;
    for (const WordsOfText* list : lists) {
        std::size_t left = most; // of either kind, the first ones of each list are enough
        std::size_t left_others = most;
        auto at = std::lower_bound(
            list->begin(), list->end(), wanted,
            [](const ListedWord& one, const std::string& text) { return one.small < text; });
        for (; at != list->end() && left > 0 && begins_with(at->small, wanted); ++at) {
            const bool same = begins_with(at->word, begun);
            if (at->word == begun || (!same && left_others == 0)) {
                continue;
            }
            --(same ? left : left_others);
            (same ? exact : others).emplace(at->small, at->word);
        }
    }
    std::vector<std::string> found;
    for (const auto* part : {&exact, &others}) {
        for (const auto& [small, word] : *part) {
            if (found.size() == most) {
                return found;
            }
            found.push_back(word);
        }
    }
    return found;
}

} // namespace vermilion
