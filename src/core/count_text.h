// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A count written for people: thousands separated by commas.

#pragma once

#include <cstdint>
#include <string>

#include "core/text_words.h"

namespace vermilion {

// n in decimal with a comma between thousands: 0, 999, 1,000, 12,408, 1,234,567. The comma is
// always used, whatever the locale (the interface is English only).
std::string with_commas(std::uint64_t n);

// "1,204 words", "1 word"; of a selection "35 of 1,204 words".
std::string words_text(std::uint64_t words);
std::string selected_words_text(std::uint64_t selected, std::uint64_t words);

// "7,310 characters, 214 lines".
std::string counts_text(const TextCount& count);

} // namespace vermilion
