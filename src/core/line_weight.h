// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// How long a line takes to be laid out, which its length alone does not tell.

#pragma once

#include <cstdint>
#include <string_view>

#include "core/text_scan.h"

namespace vermilion {

// A weight is a number of plain letters that take as long (about 7 microseconds each for every
// letter typed into the line, measured in 0.10.0). Beside its own, a character weighs as much more
// as it makes Pango do:
// - a new piece begins where the script changes, or the font (emoji, mathematical letters), or a
//   number in a right-to-left text: some 200 microseconds;
// - each tab is a piece of its own;
// - the accents piled on one letter past the first few are placed one after the other.
// Word Wrap looks for each end of a row, and lays the rest of a line with accents or invisible
// joiners out anew for it.

// The weight of the heaviest line of a UTF-8 text, shown and wrapped; lines end with LF, CR or
// both. Lines shorter than kLightLine are left out: none of them weighs enough to matter.
inline constexpr std::uint64_t kLightLine = 5000;
LineWeight heaviest_line(std::string_view utf8);

// Sets `scan.weight` from its bytes, read in the scan's own encoding; with a text that has only
// light lines, nothing is read.
void weigh_lines(ScanResult& scan);

// The same for bytes that are to be read in another encoding than the scan found: `longest_line`
// is then of the text as it will be shown, too.
void weigh_lines_as(ScanResult& scan, TextEncoding encoding);

} // namespace vermilion
