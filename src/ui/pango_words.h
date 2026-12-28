// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Where words begin and end, as Pango knows it.

#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace vermilion::ui {

// WordBreaks (flow/text_words.h) in the language of the desktop, as GTK's own text has them.
std::vector<std::uint8_t> pango_word_breaks(std::string_view line);

} // namespace vermilion::ui
