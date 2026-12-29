// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Which characters of a name must not be shown as they are, because nobody would see them.

#pragma once

#include <glib.h>

#include <cstddef>
#include <string_view>
#include <vector>

namespace vermilion {

// The characters of a valid UTF-8 text.
std::vector<gunichar> characters_of(std::string_view text);

// Whether the character at `at` never leaves the program as it is where a name is shown, in a
// window or on a terminal: a control character, a separator of lines or paragraphs, what sets the
// direction of writing, and what shows nothing at all. One that sets the direction turned a name
// and the sentence after it round, so that "report<U+202E>txt.sh" read as a text file; with one
// that shows nothing two names look the same. One that shows nothing stays where its neighbours
// give it a job, as in the spelling of Persian, Hindi, Mongolian and Thai and within an emoji.
bool never_shown_raw(const std::vector<gunichar>& text, std::size_t at);

} // namespace vermilion
