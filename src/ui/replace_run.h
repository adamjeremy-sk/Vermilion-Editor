// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// One Replace All: the matches of the text as it was at its start, replaced slice by slice.

#pragma once

#include <gtksourceview/gtksource.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/pattern_walk.h"
#include "core/search_options.h"

namespace vermilion::ui {

// What one slice of a Replace All run did.
struct ReplaceSlice {
    // The matches this slice replaced.
    std::uint64_t replaced = 0;
    // True when no match is left to replace: the run only has to be ended.
    bool finished = false;
};

// Which matches there are is settled by the text before the first replacement, as in
// g_regex_replace(), and never by what the run has written: until 0.9.0 it searched the changed
// text, so `^    ` took away every level of an indentation instead of one, and matches that touch
// were left out. A regular expression runs over a copy of the text; plain text is found in the
// buffer, all of it before the first replacement. In a range the matches are counted from its
// start, so where they could overlap (`aa` in `aaa`) they need not be the highlighted ones.
class ReplaceRun {
public:
    // The characters `from` to `to` of the buffer (0 <= from < to <= its length). Everything is
    // borrowed and must outlive the run. The buffer must not be edited by anyone else.
    ReplaceRun(GtkTextBuffer* buffer, GtkSourceSearchContext* context,
               GtkSourceSearchSettings* settings, const SearchOptions& options,
               std::string replacement, int from, int to);

    ReplaceRun(const ReplaceRun&) = delete;
    ReplaceRun& operator=(const ReplaceRun&) = delete;

    // See SearchSession::replace_run_slice().
    ReplaceSlice slice(std::uint64_t max_matches, std::int64_t deadline_us);

    std::uint64_t count() const { return count_; }
    bool gave_up() const { return walk_ != nullptr && walk_->gave_up(); }

    // The buffer is changing. An edit that is not the run's own (a paste that was asked for before
    // it began) ends the run: the places it knows are no longer the matches'.
    void edited() { disturbed_ = disturbed_ || !writing_; }
    bool disturbed() const { return disturbed_; }

    // The range as it is now.
    int from() const { return from_; }
    int to() const { return to_ + shift_; }

private:
    struct Place {
        int start = 0;
        int end = 0;
    };

    bool find_plain(const GtkTextIter& from, GtkTextIter& start, GtkTextIter& end) const;
    bool find_all(std::int64_t deadline_us);
    bool next(Place& place, std::string& with);
    void put(const Place& place, const std::string& with);

    GtkTextBuffer* buffer_;
    GtkSourceSearchContext* context_;
    GtkSourceSearchSettings* settings_;
    std::string replacement_;
    int from_;
    int to_;
    int shift_ = 0; // how much longer the text has become so far
    std::uint64_t count_ = 0;
    bool writing_ = false;
    bool disturbed_ = false;
    bool quiet_ = false; // the library's own search is off, for it would scan again after each edit

    std::unique_ptr<PatternWalk> walk_; // a regular expression, or plain text (unfolds())
    bool ends_in_line_break_ = false;   // the range does

    std::vector<Place> places_; // plain text
    std::size_t next_place_ = 0;
    bool whole_word_ = false;
    bool plain_ = false; // the search is plain text, also where walk_ finds it
    int searched_ = 0;
    bool all_found_ = false;
};

} // namespace vermilion::ui
