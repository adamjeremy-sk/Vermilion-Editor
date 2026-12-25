// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// File names as a window shows them: on one line, and no wider than it.

#pragma once

#include <string>
#include <string_view>

namespace vermilion {

// The name of the file at `path`, for a tab, a menu, a message or a question. A byte that is no
// UTF-8 becomes U+FFFD (g_filename_display_basename), and a control character its sign: a line
// break, which a file name may hold, is shown as U+240A and starts no new line.
std::string shown_basename(const std::string& path);

// The same for the whole path.
std::string shown_path(const std::string& path);

// `text` with places for a line break (U+200B, which shows nothing) in every word of more than
// 40 characters. A dialog breaks its lines only between words, so a file name of 200 characters
// made it wider than the screen, with its buttons outside.
std::string breakable_text(std::string_view text);

} // namespace vermilion
