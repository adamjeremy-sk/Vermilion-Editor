// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// PatternWalk with GLib's GRegex over one unchanged text.

#include "core/pattern_walk.h"

#include <utility>

namespace vermilion {

namespace {

// As GtkSourceView makes it, so that the matches are the ones counted and highlighted.
GRegex* compile(const SearchOptions& options) {
    int flags = G_REGEX_MULTILINE | G_REGEX_OPTIMIZE;
    if (!options.match_case) {
        flags |= G_REGEX_CASELESS;
    }
    std::string pattern = effective_search_text(options);
    if (options.whole_word) {
        pattern = "\\b" + pattern + "\\b";
    }
    return g_regex_new(pattern.c_str(), static_cast<GRegexCompileFlags>(flags),
                       G_REGEX_MATCH_DEFAULT, nullptr);
}

} // namespace

PatternWalk::PatternWalk(const SearchOptions& options, std::string text, std::size_t from)
    : text_(std::move(text)), regex_(compile(options)), from_(from) {}

bool PatternWalk::next() {
    if (regex_ == nullptr || gave_up_) {
        return false;
    }
    GError* raw = nullptr;
    gboolean found = FALSE;
    if (!begun_) {
        begun_ = true;
        GMatchInfo* match = nullptr;
        found = g_regex_match_full(regex_.get(), text_.data(), static_cast<gssize>(text_.size()),
                                   static_cast<gint>(from_), G_REGEX_MATCH_DEFAULT, &match, &raw);
        match_.reset(match);
        end_byte_ = from_;
        end_ = static_cast<int>(g_utf8_strlen(text_.data(), static_cast<gssize>(from_)));
    } else if (match_ != nullptr && g_match_info_matches(match_.get())) {
        found = g_match_info_next(match_.get(), &raw);
    }
    if (raw != nullptr) {
        gave_up_ = true;
        g_error_free(raw);
        return false;
    }
    gint start = -1;
    gint end = -1;
    if (found == FALSE || !g_match_info_fetch_pos(match_.get(), 0, &start, &end) || start < 0) {
        return false;
    }
    // A match never starts before the end of the one before it (a \K in a look ahead can end one
    // before its start: such a match has no place).
    if (static_cast<std::size_t>(start) < end_byte_ || end < start) {
        return false;
    }
    const auto first = static_cast<std::size_t>(start);
    const auto last = static_cast<std::size_t>(end);
    start_ = end_ + static_cast<int>(g_utf8_strlen(text_.data() + end_byte_,
                                                   static_cast<gssize>(first - end_byte_)));
    end_ = start_ +
           static_cast<int>(g_utf8_strlen(text_.data() + first, static_cast<gssize>(last - first)));
    start_byte_ = first;
    end_byte_ = last;
    return true;
}

std::string PatternWalk::expand(const std::string& replacement) const {
    gchar* raw = g_match_info_expand_references(match_.get(), replacement.c_str(), nullptr);
    std::unique_ptr<gchar, decltype(&g_free)> text(raw, &g_free);
    return raw != nullptr ? std::string(raw) : std::string();
}

bool can_match_nothing(const SearchOptions& options) {
    if (!options.regex || options.text.empty() || pattern_error(options).has_value()) {
        return false;
    }
    for (const char* text : {"", "a", "\n"}) {
        PatternWalk walk(options, text, 0);
        while (walk.next()) {
            if (walk.start_byte() == walk.end_byte()) {
                return true;
            }
        }
    }
    return false;
}

} // namespace vermilion
