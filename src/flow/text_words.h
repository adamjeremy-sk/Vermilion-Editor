// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Where the words of a text begin and end, by the rules of its script.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "text/edited_text.h"

namespace vermilion {

// What a place between two characters can be, as Unicode has it (UAX 29) or the system's library,
// which knows the words of scripts without blanks too.
inline constexpr std::uint8_t kCursorStop = 1; // the cursor can stand there
inline constexpr std::uint8_t kWordStart = 2;
inline constexpr std::uint8_t kWordEnd = 4;

// All of them for a line in UTF-8, with its line break: one for each character and one for the end.
using WordBreaks = std::function<std::vector<std::uint8_t>(std::string_view line)>;

// Each of the moves takes a place from which it goes on, and answers false when it has not moved,
// or has come to the end of the text. The lines that were asked for last are kept until the text
// changes, so that the next key in an enormous line does not read it again. Main loop only.
class TextWords {
public:
    // `text` is borrowed. `hidden` says whether the character at a place is out of view, as in a
    // fold; without it none is.
    TextWords(EditedText& text, WordBreaks breaks, std::function<bool(int)> hidden = nullptr);

    TextWords(const TextWords&) = delete;
    TextWords& operator=(const TextWords&) = delete;

    EditedText& text() const { return text_; }

    // 0 at the end of the text.
    char32_t character(int at);
    bool blank(int at);

    bool starts_word(int at) { return (breaks_at(at) & kWordStart) != 0; }
    bool ends_word(int at) { return (breaks_at(at) & kWordEnd) != 0; }
    bool inside_word(int at);

    bool forward_word_end(int* at) { return forward_to(kWordEnd, at); }
    bool backward_word_start(int* at) { return backward_to(kWordStart, at); }

    // The same, past what is out of view.
    bool forward_visible_word_end(int* at) { return forward_visible(kWordEnd, at); }
    bool backward_visible_word_start(int* at) { return backward_visible(kWordStart, at); }
    bool forward_cursor(int* at) { return forward_visible(kCursorStop, at); }
    bool backward_cursor(int* at) { return backward_visible(kCursorStop, at); }

    // Behind the first `character` in view from `at` on that ends at `limit` or before, or at the
    // last one in view before `at` that begins at `limit` or after. False when there is none.
    bool find(char32_t character, int* at, int limit);
    bool find_back(char32_t character, int* at, int limit);

private:
    struct Line {
        int from = 0;
        int to = -1; // behind its line break; before `from`: nothing is held
        bool last = false;
        std::string bytes;
        std::u32string characters;
        std::vector<std::uint8_t> breaks; // empty until they are asked for
    };

    Line& line_at(int at);
    const std::vector<std::uint8_t>& breaks_of(Line& line);
    std::uint8_t breaks_at(int at);
    bool in_view(int at) const { return !hidden_ || !hidden_(at); }
    bool forward_to(std::uint8_t what, int* at);
    bool backward_to(std::uint8_t what, int* at);
    bool forward_visible(std::uint8_t what, int* at);
    bool backward_visible(std::uint8_t what, int* at);

    EditedText& text_;
    WordBreaks word_breaks_;
    std::function<bool(int)> hidden_;
    std::array<Line, 4> lines_;
    bool held_ = false;    // one of lines_ holds something
    std::size_t next_ = 0; // the one of lines_ that another line takes
    std::unique_ptr<EditedText::Listener> changes_;
};

} // namespace vermilion
