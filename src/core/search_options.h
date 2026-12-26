// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The options of a search (text, case, whole word, regex) and the check of its pattern.

#pragma once

#include <glib.h>

#include <optional>
#include <string>

namespace vermilion {

// What the Find and Replace windows hold. With regex off the search is literal: a backslash in the
// text is a backslash, never an escape.
struct SearchOptions {
    std::string text;
    bool match_case = false;
    bool whole_word = false;
    bool regex = false;
};

inline bool operator==(const SearchOptions& a, const SearchOptions& b) {
    return a.text == b.text && a.match_case == b.match_case && a.whole_word == b.whole_word &&
           a.regex == b.regex;
}

inline bool operator!=(const SearchOptions& a, const SearchOptions& b) {
    return !(a == b);
}

// True when there is something to search for: the text is not empty. (An empty text switches the
// search off; it is not an error.)
inline bool search_enabled(const SearchOptions& options) {
    return !options.text.empty();
}

// The pattern that finds what `options` ask for: the one engine of every search in the program (an
// open document, the Compare window, the Help page) is GLib's GRegex over this pattern.
// - A regular expression: the text as typed. Whole word puts it between two \b, in a group that
//   captures nothing: without the group "foo|bar" found the foo at the start of "foobar".
// - Plain text: its characters escaped, with an accent on its letter or behind it (é as one
//   character or as two). A letter is not found where an accent follows that was not typed. Whole
//   word wants no letter, digit or underscore beside it, so that "foo()" can be one too.
std::string search_pattern(const SearchOptions& options);

// That pattern compiled, or null with `error` set (GLib's, owned by the caller; may be null). In a
// regular expression `^` and `$` stand at the ends of every line, and a line ends with a line feed
// alone: GLib's default took a page break in the middle of a line for a line's end, too.
GRegex* compile_search(const SearchOptions& options, GError** error);

// Why the text is not a valid regular expression, as GLib words it, or nothing: nothing for plain
// text (unless it is too long, which has words of our own), when the text is empty, and when the
// pattern compiles, alone and, with whole_word, inside its group (a trailing "# comment" under (?x)
// swallows the closing parenthesis). Exact wording is GLib's (and may be translated), so callers
// show it and never compare it.
std::optional<std::string> pattern_error(const SearchOptions& options);

} // namespace vermilion
