// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// One regular expression of a language, compiled with PCRE2 and matched against a line.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <string_view>

#include "core/result.h"

struct pcre2_real_code_8; // PCRE2's own name for its pcre2_code

namespace vermilion {

// It keeps its last match, so it belongs to one thread: the main one.
class LanguagePattern {
public:
    static constexpr std::size_t kNone = std::string::npos;
    // The most bytes of a pattern. The longest of the program's own have 19,000.
    static constexpr std::size_t kLongest = 1000000;

    // `anchored`: it matches only where match() begins.
    // One from a file that is not the program's own (`trusted` false) is never made into machine
    // code, and its matches may take much less.
    static Result<std::shared_ptr<const LanguagePattern>> make(std::string text, bool anchored,
                                                               bool trusted = true);

    ~LanguagePattern();
    LanguagePattern(const LanguagePattern&) = delete;
    LanguagePattern& operator=(const LanguagePattern&) = delete;

    const std::string& text() const { return text_; }

    // Looks for a match in `line` from the byte `from` on; what stands before it is in view. A
    // match that would take too much work counts as none, and so does one that is not found
    // `until` the monotonic clock (g_get_monotonic_time()) says so. That time holds within a match
    // too, in a long line and for a pattern that is not trusted.
    bool match(std::string_view line, std::size_t from,
               std::int64_t until = std::numeric_limits<std::int64_t>::max()) const;

    // Whether the last match() gave up, instead of finding out that there is none.
    bool gave_up() const;

    // The last match, in bytes: `group` 0 is the whole of it. kNone for a group that took no part.
    std::size_t start(int group = 0) const;
    std::size_t end(int group = 0) const;
    // What stands between two of those places.
    std::string matched(std::size_t from, std::size_t to) const;
    // The number of a named group, or -1.
    int group(const std::string& name) const;

private:
    struct Compiled;
    pcre2_real_code_8* compile(std::uint32_t flags, int* error, std::size_t* where) const;
    const pcre2_real_code_8* watched() const;
    int search(const pcre2_real_code_8* code, std::string_view line, std::size_t from,
               std::int64_t until) const;
    explicit LanguagePattern(std::string text);

    std::string text_;
    std::unique_ptr<Compiled> compiled_;
};

// Whether the pattern has a part \%{...@start}, which stands for what a group of the context's
// start has matched.
bool needs_start(std::string_view text);

// `text` with each \%{name@start} replaced by what `group` gives for the name, taken literally. It
// ends early where it gets longer than a pattern may be.
std::string with_start(std::string_view text,
                       const std::function<std::string(const std::string&)>& group);

// The place of each \%{...} from `from` on: where it begins, where it ends and what is inside.
struct PatternPart {
    std::size_t begin = 0;
    std::size_t end = 0;
    std::string inside;
};
bool next_part(std::string_view text, std::size_t from, PatternPart* part);

} // namespace vermilion
