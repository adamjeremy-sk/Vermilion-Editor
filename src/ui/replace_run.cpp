// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// ReplaceRun: the matches of the unchanged text in order, and each replacement at its place.

#include "ui/replace_run.h"

#include <set>
#include <utility>

#include "ui/gtkx/string.h"

namespace vermilion::ui {

namespace {

bool too_late(std::int64_t deadline_us) {
    return deadline_us != 0 && g_get_monotonic_time() >= deadline_us;
}

// Whether a character of the text becomes several without its case, as the sharp s and a ligature
// do. GTK's search that ignores the case then gives places that are off by one, and takes the sharp
// s for a match of a single s.
bool unfolds(const std::string& text) {
    std::set<gunichar> seen;
    for (const char* at = text.c_str(); *at != '\0'; at = g_utf8_next_char(at)) {
        const gunichar letter = g_utf8_get_char(at);
        if (letter < 0x80 || !seen.insert(letter).second) {
            continue;
        }
        const auto length = [](const char* bytes, gssize size) {
            g_autofree char* whole = g_utf8_normalize(bytes, size, G_NORMALIZE_NFD);
            return whole != nullptr ? g_utf8_strlen(whole, -1) : 0;
        };
        const gssize size = g_utf8_next_char(at) - at;
        g_autofree char* folded = g_utf8_casefold(at, size);
        if (length(folded, -1) != length(at, size)) {
            return true;
        }
    }
    return false;
}

// The same plain text as a pattern: with an accent on its letter or behind it, as GTK finds both,
// and with a word's first and last letter where whole words are asked for, as GtkSourceView does.
SearchOptions as_pattern(const SearchOptions& plain) {
    SearchOptions options = plain;
    options.regex = true;
    options.text.clear();
    std::set<std::string> forms = {plain.text};
    for (const GNormalizeMode mode : {G_NORMALIZE_NFC, G_NORMALIZE_NFD}) {
        g_autofree char* form = g_utf8_normalize(plain.text.c_str(), -1, mode);
        forms.insert(form != nullptr ? form : plain.text);
    }
    for (const std::string& form : forms) {
        options.text += options.text.empty() ? "(?:" : "|";
        options.text +=
            gtkx::take_string(g_regex_escape_string(form.c_str(), static_cast<int>(form.size())));
    }
    options.text += ")";
    if (plain.whole_word) {
        options.text = "(?=\\w)" + options.text + "(?<=\\w)";
    }
    return options;
}

} // namespace

ReplaceRun::ReplaceRun(GtkTextBuffer* buffer, GtkSourceSearchContext* context,
                       GtkSourceSearchSettings* settings, const SearchOptions& options,
                       std::string replacement, int from, int to)
    : buffer_(buffer), context_(context), settings_(settings), replacement_(std::move(replacement)),
      from_(from), to_(to), whole_word_(options.whole_word), searched_(from) {
    plain_ = !options.regex;
    if (plain_ && options.match_case) {
        return;
    }
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_bounds(buffer_, &start, &end);
    std::string text = gtkx::take_string(gtk_text_buffer_get_text(buffer_, &start, &end, TRUE));
    if (plain_ && !unfolds(text)) {
        return;
    }
    const char* at = g_utf8_offset_to_pointer(text.c_str(), from);
    const auto first = static_cast<std::size_t>(at - text.c_str());
    walk_ = std::make_unique<PatternWalk>(plain_ ? as_pattern(options) : options, std::move(text),
                                          first);
    GtkTextIter last;
    gtk_text_buffer_get_iter_at_offset(buffer_, &last, to_);
    ends_in_line_break_ = gtk_text_iter_starts_line(&last) != FALSE;
}

// The next match of plain text, as the library finds it (basic_forward_search()): its own function
// goes back to the start of the matches that touch first, for each of them, which took a minute
// for a few thousand. Whole words never touch, and what a word is the library knows.
bool ReplaceRun::find_plain(const GtkTextIter& from, GtkTextIter& start, GtkTextIter& end) const {
    if (whole_word_) {
        gboolean wrapped = FALSE;
        return gtk_source_search_context_forward(context_, &from, &start, &end, &wrapped) !=
                   FALSE &&
               wrapped == FALSE;
    }
    const char* text = gtk_source_search_settings_get_search_text(settings_); // borrowed
    int flags = GTK_TEXT_SEARCH_TEXT_ONLY;
    if (gtk_source_search_settings_get_case_sensitive(settings_) == FALSE) {
        flags |= GTK_TEXT_SEARCH_CASE_INSENSITIVE;
    }
    return text != nullptr &&
           gtk_text_iter_forward_search(&from, text, static_cast<GtkTextSearchFlags>(flags), &start,
                                        &end, nullptr) != FALSE;
}

// Plain text: every match in the range, before anything is replaced. False when the time is over.
bool ReplaceRun::find_all(std::int64_t deadline_us) {
    while (!all_found_) {
        GtkTextIter from;
        gtk_text_buffer_get_iter_at_offset(buffer_, &from, searched_);
        GtkTextIter start;
        GtkTextIter end;
        const bool found = find_plain(from, start, end);
        const Place place{found ? gtk_text_iter_get_offset(&start) : 0,
                          found ? gtk_text_iter_get_offset(&end) : 0};
        if (!found || place.end > to_ || place.end <= searched_) {
            all_found_ = true;
            break;
        }
        places_.push_back(place);
        searched_ = place.end;
        if (too_late(deadline_us)) {
            return false;
        }
    }
    return true;
}

// The next match that lies wholly in the range, and its replacement.
bool ReplaceRun::next(Place& place, std::string& with) {
    if (walk_ == nullptr) {
        if (next_place_ == places_.size()) {
            return false;
        }
        place = places_[next_place_++];
        with = replacement_;
        return true;
    }
    if (!walk_->next() || walk_->end() > to_) {
        return false;
    }
    // Whole lines are selected up to the start of the line below, which is not one of them.
    if (walk_->start() == to_ && ends_in_line_break_ && from_ < to_) {
        return false;
    }
    place = Place{walk_->start(), walk_->end()};
    with = plain_ ? replacement_ : walk_->expand(replacement_);
    return true;
}

void ReplaceRun::put(const Place& place, const std::string& with) {
    if (!quiet_) {
        quiet_ = true;
        gtk_source_search_settings_set_search_text(settings_, nullptr);
    }
    writing_ = true;
    const int before = gtk_text_buffer_get_char_count(buffer_);
    GtkTextIter start;
    gtk_text_buffer_get_iter_at_offset(buffer_, &start, place.start + shift_);
    if (place.end > place.start) {
        GtkTextIter end = start;
        gtk_text_iter_forward_chars(&end, place.end - place.start);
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
    if (walk_ == nullptr && !find_all(deadline_us)) {
        return result;
    }
    for (;;) {
        Place place;
        std::string with;
        if (disturbed_ || !next(place, with)) {
            result.finished = true;
            break;
        }
        put(place, with);
        ++result.replaced;
        ++count_;
        if (max_matches != 0 && result.replaced >= max_matches) {
            break;
        }
        if (too_late(deadline_us)) {
            break;
        }
    }
    return result;
}

} // namespace vermilion::ui
