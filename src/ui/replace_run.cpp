// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// ReplaceRun: the matches of the unchanged text in order, and each replacement at its place.

#include "ui/replace_run.h"

#include <utility>

#include "ui/gtkx/string.h"

namespace vermilion::ui {

ReplaceRun::ReplaceRun(GtkTextBuffer* buffer, const SearchOptions& options, std::string replacement,
                       int from, int to)
    : buffer_(buffer), replacement_(std::move(replacement)), from_(from), to_(to) {
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_bounds(buffer_, &start, &end);
    std::string text = gtkx::take_string(gtk_text_buffer_get_text(buffer_, &start, &end, TRUE));
    const char* at = g_utf8_offset_to_pointer(text.c_str(), from);
    const auto first = static_cast<std::size_t>(at - text.c_str());
    walk_ = std::make_unique<PatternWalk>(options, std::move(text), first);
    GtkTextIter last;
    gtk_text_buffer_get_iter_at_offset(buffer_, &last, to_);
    ends_in_line_break_ = gtk_text_iter_starts_line(&last) != FALSE;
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
    const int before = gtk_text_buffer_get_char_count(buffer_);
    GtkTextIter start;
    gtk_text_buffer_get_iter_at_offset(buffer_, &start, walk_->start() + shift_);
    if (walk_->end() > walk_->start()) {
        GtkTextIter end = start;
        gtk_text_iter_forward_chars(&end, walk_->end() - walk_->start());
        gtk_text_buffer_delete(buffer_, &start, &end);
    }
    if (!with.empty()) {
        gtk_text_buffer_insert(buffer_, &start, with.data(), static_cast<int>(with.size()));
    }
    shift_ += gtk_text_buffer_get_char_count(buffer_) - before;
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

} // namespace vermilion::ui
