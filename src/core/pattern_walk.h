// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The matches of a search in a text, one after the other, each with its replacement.

#pragma once

#include <glib.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "core/search_options.h"

namespace vermilion {

// Goes through the matches that g_regex_replace() would replace, in its order, also those of no
// length (`^` at the start of every line). The text never changes while it does, so a replacement
// is never searched again, and `^`, `\b` and a look behind see what was there before the first one.
class PatternWalk {
public:
    // `options` have a text and no pattern_error(); `text` is valid UTF-8 and starts to be searched
    // at the byte `from`, with everything before it in view.
    PatternWalk(const SearchOptions& options, std::string text, std::size_t from);
    ~PatternWalk() = default;

    PatternWalk(const PatternWalk&) = delete;
    PatternWalk& operator=(const PatternWalk&) = delete;

    // Goes to the next match: false when there is none, or when the search gave up or was stopped.
    bool next();

    // `stop` is asked while next() looks for a match, about every tenth of a second at the latest.
    // When it says true, next() ends without a match and stopped() is true; the next call goes on
    // from there. Not for the few patterns that have to see the whole text (see .cpp).
    void ask(std::function<bool()> stop) { stop_ = std::move(stop); }
    bool stopped() const { return stopped_; }

    // The match that next() went to: its place in characters and in bytes.
    int start() const { return start_; }
    int end() const { return end_; }
    std::size_t start_byte() const { return start_byte_; }
    std::size_t end_byte() const { return end_byte_; }

    // What takes its place: `replacement` itself for plain text, else by GLib's replacement syntax.
    // It has no replacement_error().
    std::string expand(const std::string& replacement) const;

    // The pattern needed too much work on this text (PCRE2's limits).
    bool gave_up() const { return gave_up_; }

private:
    enum class Look { Found, None, GaveUp, Stopped };
    struct Engine; // the compiled pattern and the places of the last match
    struct FreeEngine {
        void operator()(Engine* engine) const;
    };
    struct FreeRegex {
        void operator()(GRegex* regex) const { g_regex_unref(regex); }
    };

    Look search();
    int call(std::uint32_t flags) const;
    void fit_part(double size, double took_us);
    std::size_t next_character(std::size_t at) const;

    std::string text_;
    SearchOptions options_;
    std::unique_ptr<Engine, FreeEngine> engine_;       // null when the pattern does not compile
    mutable std::unique_ptr<GRegex, FreeRegex> regex_; // for expand()
    std::function<bool()> stop_;
    bool in_parts_ = true;
    std::size_t part_ = 0;       // bytes
    double last_size_ = 0;       // of the part before,
    double last_took_us_ = 0;    // its time,
    double own_us_ = 0;          // and what a call seems to take however small its part is
    std::size_t from_ = 0;       // the next match is looked for from here,
    std::size_t at_ = 0;         // and none starts before here
    std::size_t found_from_ = 0; // at_ when this match was found
    std::size_t last_start_ = std::string::npos; // what the last search found
    std::size_t last_end_ = std::string::npos;
    bool stopped_ = false;
    bool gave_up_ = false;
    std::size_t start_byte_ = 0;
    std::size_t end_byte_ = 0;
    int start_ = 0;
    int end_ = 0;
};

} // namespace vermilion
