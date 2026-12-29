// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// File names as a window shows them: on one line, and no wider than it.

#pragma once

#include <glib.h>

#include <cstddef>
#include <string>
#include <string_view>

namespace vermilion {

// Whether `character` never leaves the program as it is where a name is shown, in a window or on a
// terminal: a control character, a separator of lines or paragraphs, what sets the direction of
// writing, and what shows nothing at all. One that sets the direction turned a name and the
// sentence after it round, so that "report<U+202E>txt.sh" read as a text file; with one that shows
// nothing two names look the same. `before` is the character before it in the text, 0 at the
// start: a joiner and a selector of a letter's form belong to what they follow, in Persian, Hindi,
// Japanese and emoji among others, and do nothing behind a letter of ASCII.
bool never_shown_raw(gunichar character, gunichar before);

// The most characters of a name in a message; the middle of a longer one is left out, with an
// ellipsis in its place. A whole file given as a name stopped the window for minutes.
inline constexpr std::size_t kLongestShown = 200;

// `text` (UTF-8) with its middle left out when it has more than kLongestShown characters.
std::string shortened(std::string text);

// The words of a name that is not a path of this computer, such as the address of a file elsewhere,
// under the rules of shown_basename().
std::string shown_name(const std::string& name);

// The name of the file at `path`, for a tab, a menu, a message or a question. A byte that is no
// UTF-8 becomes U+FFFD (g_filename_display_basename), and a control character its sign: a line
// break, which a file name may hold, is shown as U+240A and starts no new line. The other
// characters of never_shown_raw() become U+FFFD too, and the name is shortened().
std::string shown_basename(const std::string& path);

// The same for the whole path.
std::string shown_path(const std::string& path);

// The whole path without a limit on its length, for a hint that has room for it.
std::string shown_whole_path(const std::string& path);

// `text` with every word of more than twice kLongestShown characters shortened(): the last door
// before a message is shown, for a name that comes inside a reason of the system.
std::string short_words(std::string_view text);

// The short_words() of `text` with places for a line break (U+200B, which shows nothing) in every
// word of more than 40 characters. A dialog breaks its lines only between words, so a file name of
// 200 characters made it wider than the screen, with its buttons outside. What never_shown_raw()
// names becomes U+FFFD, but for line breaks and tabs.
std::string breakable_text(std::string_view text);

} // namespace vermilion
