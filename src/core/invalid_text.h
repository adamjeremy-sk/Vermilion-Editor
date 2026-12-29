// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The text of a file whose bytes are partly invalid in its encoding: what is invalid is shown as
// escapes ("\FF").

#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "core/text_format.h"

namespace vermilion {

// A part of a text: characters, or bytes that are none in UTF-8 (NUL counts as one of those).
struct TextPart {
    std::size_t begin = 0;
    std::size_t end = 0;
    bool valid = true;
};
// The part that begins at `from`, which is before the end of `text`.
TextPart text_part_at(std::string_view text, std::size_t from);

// Whether a whole text is characters.
bool all_characters(std::string_view text);

// The bytes as the editor shows them, each as "\FF". A line break comes after every 80: such bytes
// can go on for the whole of a file, and a line that long takes seconds to draw.
inline constexpr std::size_t kEscapesInLine = 80;
std::string escapes_of(std::string_view bytes);

// When part of `bytes` is not valid in `encoding`, this gives their text in UTF-8, with each such
// part as bytes that UTF-8 forbids, so that the editor shows them as escapes:
// - Windows-1252: the bytes 81, 8D, 8F, 90 and 9D, which it leaves undefined, stay as they are;
// - UTF-16: half a surrogate pair on its own becomes the three bytes that UTF-8's pattern gives its
//   number (ED A0 80 for D800, ED BF BF for DFFF), since its own two bytes could pass for text.
// In UTF-16 a byte left over at the end is then added as it is. A byte-order mark is text like any
// other (U+FEFF), and so are NUL and the line endings.
//
// Nothing when no part is invalid in that way: the bytes can be converted as they are then. Always
// nothing for UTF-8, whose invalid bytes stay as they are, and for Latin-1, where every byte is
// valid. A last byte without its pair does not count: it is shown as an escape.
std::optional<std::string> text_with_invalid_parts(std::string_view bytes, TextEncoding encoding);

} // namespace vermilion
