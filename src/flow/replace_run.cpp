// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// ReplaceRun: the matches of the unchanged text in order, and each replacement at its place.

#include "flow/replace_run.h"

#include <glib.h>

#include <utility>

namespace vermilion {

ReplaceRun::ReplaceRun(EditedText& text, const SearchOptions& options, std::string replacement,
                       int from, int to)
    : text_(text), replacement_(std::move(replacement)), from_(from), to_(to),
      ends_in_line_break_(text.starts_line(to)) {
    std::string whole = text_.all();
    const char* at = g_utf8_offset_to_pointer(whole.c_str(), from);
    const auto first = static_cast<std::size_t>(at - whole.c_str());
    walk_ = std::make_unique<PatternWalk>(options, std::move(whole), first);
}

// Goes to the next match that lies wholly in the range.
bool ReplaceRun::next() {
    if (!walk_->next() || walk_->end() > to_) {
        return false;
    }
    // Whole lines are selected up to the start of the line below, which is not one of them.
    return walk_->start() != to_ || !ends_in_line_break_;
}

void ReplaceRun::put() {
    const std::string with = walk_->expand(replacement_);
    writing_ = true;
    const int before = text_.characters();
    text_.replace(walk_->start() + shift_, walk_->end() + shift_, with);
    shift_ += text_.characters() - before;
    writing_ = false;
}

ReplaceSlice ReplaceRun::slice(std::uint64_t max_matches, std::int64_t deadline_us) {
    ReplaceSlice result;
    walk_->ask([deadline_us] { return deadline_us != 0 && g_get_monotonic_time() >= deadline_us; });
    do {
        if (disturbed_ || !next()) {
            result.finished = disturbed_ || !walk_->stopped();
            break;
        }
        put();
        ++result.replaced;
        ++count_;
    } while ((max_matches == 0 || result.replaced < max_matches) &&
             (deadline_us == 0 || g_get_monotonic_time() < deadline_us));
    return result;
}

} // namespace vermilion
