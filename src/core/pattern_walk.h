// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The matches of a regular expression in a text, one after the other, each with its replacement.

#pragma once

#include <glib.h>

#include <cstddef>
#include <memory>
#include <string>

#include "core/search_options.h"

namespace vermilion {

// Goes through the matches that g_regex_replace() would replace, in its order, also those of no
// length (`^` at the start of every line). The text never changes while it does, so a replacement
// is never searched again, and `^`, `\b` and a look behind see what was there before the first one.
class PatternWalk {
public:
    // `options` is a regular expression without an error (pattern_error()); `text` is valid UTF-8
    // and starts to be searched at the byte `from`, with everything before it in view.
    PatternWalk(const SearchOptions& options, std::string text, std::size_t from);

    PatternWalk(const PatternWalk&) = delete;
    PatternWalk& operator=(const PatternWalk&) = delete;

    // Goes to the next match: false when there is none, or when the search gave up.
    bool next();

    // The match that next() went to: its place in characters and in bytes.
    int start() const { return start_; }
    int end() const { return end_; }
    std::size_t start_byte() const { return start_byte_; }
    std::size_t end_byte() const { return end_byte_; }

    // What takes its place, by GLib's replacement syntax. `replacement` has no replacement_error().
    std::string expand(const std::string& replacement) const;

    // The pattern needed too much work on this text (PCRE2's limits).
    bool gave_up() const { return gave_up_; }

private:
    struct FreeMatch {
        void operator()(GMatchInfo* info) const { g_match_info_free(info); }
    };
    struct FreeRegex {
        void operator()(GRegex* regex) const { g_regex_unref(regex); }
    };

    std::string text_; // before match_, which points into it
    std::unique_ptr<GRegex, FreeRegex> regex_;
    std::unique_ptr<GMatchInfo, FreeMatch> match_;
    std::size_t from_ = 0;
    bool begun_ = false;
    bool gave_up_ = false;
    std::size_t start_byte_ = 0;
    std::size_t end_byte_ = 0;
    int start_ = 0;
    int end_ = 0;
};

// True when the pattern can match a place without any character: `^`, `$`, `\b`, `x*`. Find has
// nothing to select there. False for a search that is no regular expression or has an error.
bool can_match_nothing(const SearchOptions& options);

} // namespace vermilion
