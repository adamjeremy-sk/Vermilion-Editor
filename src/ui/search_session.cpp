// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A search over one text buffer: options, count and position, Find Next and Previous, Replace.

#include "ui/search_session.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/pattern_walk.h"
#include "core/search_replacement.h"
#include "ui/gtkx/string.h"

namespace vermilion::ui {

namespace {

// Up to this many characters a pattern without a match is tried on the text itself.
constexpr int kMostLookedThrough = 1000000;

} // namespace

SearchSession::SearchSession(GtkSourceBuffer* buffer)
    : buffer_(gtkx::ObjectPtr<GtkSourceBuffer>::ref(buffer)),
      inserting_(gtkx::connect<void(GtkTextBuffer*, GtkTextIter*, const char*, int)>(
          buffer, "insert-text",
          [this](GtkTextBuffer*, GtkTextIter* at, const char*, int) { on_edit(*at, *at); })),
      deleting_(gtkx::connect<void(GtkTextBuffer*, GtkTextIter*, GtkTextIter*)>(
          buffer, "delete-range",
          [this](GtkTextBuffer*, GtkTextIter* start, GtkTextIter* end) { on_edit(*start, *end); })),
      settings_(gtkx::ObjectPtr<GtkSourceSearchSettings>::adopt(gtk_source_search_settings_new())),
      context_(gtkx::ObjectPtr<GtkSourceSearchContext>::adopt(
          gtk_source_search_context_new(buffer_.get(), settings_.get()))) {
    gtk_source_search_settings_set_wrap_around(settings_.get(), TRUE);
    count_connection_ = gtkx::connect<void(GObject*, GParamSpec*)>(
        context_.get(), "notify::occurrences-count",
        [this](GObject*, GParamSpec*) { count_changed(); });
    error_connection_ = gtkx::connect<void(GObject*, GParamSpec*)>(
        context_.get(), "notify::regex-error", [this](GObject*, GParamSpec*) { count_changed(); });
}

SearchSession::~SearchSession() {
    end_replace_run();
}

void SearchSession::set_options(const SearchOptions& options) {
    options_ = options;
    places_only_.reset();
    error_ = pattern_error(options);
    paused_ = false;
    resume_.stop();
    gtk_source_search_settings_set_case_sensitive(settings_.get(), options.match_case);
    gtk_source_search_settings_set_at_word_boundaries(settings_.get(), options.whole_word);
    gtk_source_search_settings_set_regex_enabled(settings_.get(), options.regex);
    set_search_text();
}

void SearchSession::set_search_text() {
    const std::string text = active() ? effective_search_text(options_) : std::string();
    gtk_source_search_settings_set_search_text(settings_.get(), text.c_str());
}

bool SearchSession::searching() const {
    return paused_ ||
           (active() && gtk_source_search_context_get_occurrences_count(context_.get()) < 0);
}

int SearchSession::count() const {
    if (!active()) {
        return 0;
    }
    return paused_ ? -1 : gtk_source_search_context_get_occurrences_count(context_.get());
}

namespace {

// Whether `at` stands in the highlight of matches that touch each other: one tag with a background
// that goes on for so long. The colours of a long comment have none.
bool in_long_highlight(const GtkTextIter& at) {
    constexpr int kLong = 200;
    for (const bool before : {false, true}) {
        GtkTextIter place = at;
        if (before && gtk_text_iter_backward_char(&place) == FALSE) {
            break;
        }
        std::unique_ptr<GSList, decltype(&g_slist_free)> tags(gtk_text_iter_get_tags(&place),
                                                              &g_slist_free);
        for (const GSList* one = tags.get(); one != nullptr; one = one->next) {
            auto* tag = static_cast<GtkTextTag*>(one->data);
            gboolean background = FALSE;
            g_object_get(tag, "background-set", &background, nullptr);
            if (background == FALSE) {
                continue;
            }
            GtkTextIter start = place;
            GtkTextIter end = place;
            if (!gtk_text_iter_starts_tag(&start, tag)) {
                gtk_text_iter_backward_to_tag_toggle(&start, tag);
            }
            gtk_text_iter_forward_to_tag_toggle(&end, tag);
            if (gtk_text_iter_get_offset(&end) - gtk_text_iter_get_offset(&start) >= kLong) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

// After an edit GtkSourceView 5.12 searches the touching matches around it again, in a time that
// grows with the third power of their number: with 2,000 of them one letter took a minute. The
// whole search from the start takes less than a second for as many, so there it is that, once the
// typing pauses. While the first search still runs the count is not known, and the highlights that
// are there already count.
void SearchSession::on_edit(const GtkTextIter& start, const GtkTextIter& end) {
    constexpr int kFew = 100;
    constexpr unsigned kPauseMs = 400;
    if (run_ != nullptr) {
        run_->edited();
        return;
    }
    places_only_.reset();
    if (!active()) {
        return;
    }
    if (!paused_) {
        const int known = gtk_source_search_context_get_occurrences_count(context_.get());
        if ((known >= 0 && known < kFew) || !(in_long_highlight(start) || in_long_highlight(end))) {
            return;
        }
        paused_ = true;
        gtk_source_search_settings_set_search_text(settings_.get(), nullptr);
    }
    resume_.start(kPauseMs, [this] { resume(); });
}

void SearchSession::resume() {
    resume_.stop();
    if (paused_) {
        paused_ = false;
        set_search_text();
    }
}

bool SearchSession::places_only() {
    if (!options_.regex || count() != 0) {
        return false;
    }
    if (!places_only_) {
        places_only_ = can_match_nothing(options_);
        GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_.get());
        if (!*places_only_ && gtk_text_buffer_get_char_count(buffer) <= kMostLookedThrough) {
            GtkTextIter start;
            GtkTextIter end;
            gtk_text_buffer_get_bounds(buffer, &start, &end);
            places_only_ =
                PatternWalk(options_,
                            gtkx::take_string(gtk_text_buffer_get_text(buffer, &start, &end, TRUE)),
                            0)
                    .next();
        }
    }
    return *places_only_;
}

int SearchSession::position() const {
    if (!active()) {
        return 0;
    }
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_selection_bounds(GTK_TEXT_BUFFER(buffer_.get()), &start, &end);
    return gtk_source_search_context_get_occurrence_position(context_.get(), &start, &end);
}

bool SearchSession::gave_up() const {
    if (!active()) {
        return false;
    }
    GError* raw = gtk_source_search_context_get_regex_error(context_.get());
    std::unique_ptr<GError, decltype(&g_error_free)> error(raw, &g_error_free);
    return error != nullptr && error->domain == G_REGEX_ERROR && error->code == G_REGEX_ERROR_MATCH;
}

FindResult SearchSession::find_next() {
    return find(true);
}

FindResult SearchSession::find_previous() {
    return find(false);
}

FindResult SearchSession::find(bool forward) {
    FindResult result;
    if (!active()) {
        return result;
    }
    resume();
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_selection_bounds(GTK_TEXT_BUFFER(buffer_.get()), &start, &end);
    GtkTextIter match_start;
    GtkTextIter match_end;
    gboolean has_wrapped = FALSE;
    const gboolean found =
        forward ? gtk_source_search_context_forward(context_.get(), &end, &match_start, &match_end,
                                                    &has_wrapped)
                : gtk_source_search_context_backward(context_.get(), &start, &match_start,
                                                     &match_end, &has_wrapped);
    if (found == FALSE) {
        return result;
    }
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_.get());
    if (forward) {
        gtk_text_buffer_select_range(buffer, &match_end, &match_start);
    } else {
        gtk_text_buffer_select_range(buffer, &match_start, &match_end);
    }
    result.found = true;
    result.wrapped = (has_wrapped != FALSE);
    return result;
}

// Whether the text from `start` to `end` is a match, and nothing shorter or longer is.
bool SearchSession::is_match(const GtkTextIter& start, const GtkTextIter& end) const {
    GtkTextIter match_start;
    GtkTextIter match_end;
    gboolean wrapped = FALSE;
    return !gtk_text_iter_equal(&start, &end) &&
           gtk_source_search_context_forward(context_.get(), &start, &match_start, &match_end,
                                             &wrapped) != FALSE &&
           gtk_text_iter_equal(&start, &match_start) && gtk_text_iter_equal(&end, &match_end);
}

// What takes the place of the match at `start`, or nothing when the pattern sees no match there.
std::optional<std::string> SearchSession::expanded(const std::string& replacement, int start,
                                                   int end) const {
    if (!options_.regex) {
        return replacement;
    }
    GtkTextIter first;
    GtkTextIter last;
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_.get());
    gtk_text_buffer_get_bounds(buffer, &first, &last);
    std::string text = gtkx::take_string(gtk_text_buffer_get_text(buffer, &first, &last, TRUE));
    const char* at = g_utf8_offset_to_pointer(text.c_str(), start);
    const auto from = static_cast<std::size_t>(at - text.c_str());
    PatternWalk walk(options_, std::move(text), from);
    if (!walk.next() || walk.start() != start || walk.end() != end) {
        return std::nullopt;
    }
    return walk.expand(replacement);
}

// The next match is the next one of the text as it was: in the changed text the replacement could
// be part of a new one.
ReplaceResult SearchSession::replace(const std::string& replacement) {
    ReplaceResult result;
    if (refuses(replacement)) {
        result.refused = true;
        return result;
    }
    if (!active()) {
        return result;
    }
    resume();
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_.get());
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_selection_bounds(buffer, &start, &end);
    std::optional<std::string> with;
    if (is_match(start, end)) {
        with =
            expanded(replacement, gtk_text_iter_get_offset(&start), gtk_text_iter_get_offset(&end));
    }
    if (!with) {
        result.next = find(true);
        return result;
    }
    GtkTextIter next_start;
    GtkTextIter next_end;
    gboolean wrapped = FALSE;
    const bool has_next = gtk_source_search_context_forward(context_.get(), &end, &next_start,
                                                            &next_end, &wrapped) != FALSE &&
                          wrapped == FALSE;
    const int from = has_next ? gtk_text_iter_get_offset(&next_start) : 0;
    const int to = has_next ? gtk_text_iter_get_offset(&next_end) : 0;
    const int before = gtk_text_buffer_get_char_count(buffer);
    gtk_text_buffer_begin_user_action(buffer);
    gtk_text_buffer_delete(buffer, &start, &end);
    gtk_text_buffer_insert(buffer, &start, with->data(), static_cast<int>(with->size()));
    gtk_text_buffer_end_user_action(buffer);
    gtk_text_buffer_place_cursor(buffer, &start);
    result.replaced = true;
    if (has_next) {
        const int shift = gtk_text_buffer_get_char_count(buffer) - before;
        gtk_text_buffer_get_iter_at_offset(buffer, &next_start, from + shift);
        gtk_text_buffer_get_iter_at_offset(buffer, &next_end, to + shift);
    } else {
        resume(); // the replacement was an edit like any other
        GtkTextIter top;
        gtk_text_buffer_get_start_iter(buffer, &top);
        if (gtk_source_search_context_forward(context_.get(), &top, &next_start, &next_end,
                                              nullptr) == FALSE) {
            return result;
        }
        result.next.wrapped = true;
    }
    gtk_text_buffer_select_range(buffer, &next_end, &next_start);
    result.next.found = true;
    return result;
}

bool SearchSession::begin_replace_run(const std::string& replacement, int from, int to) {
    if (run_ != nullptr || refuses(replacement) || !active()) {
        return false;
    }
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_.get());
    from = std::max(from, 0);
    to = std::min(to, gtk_text_buffer_get_char_count(buffer));
    if (from >= to) {
        return false;
    }
    resume();
    gtk_text_buffer_begin_user_action(buffer);
    run_ = std::make_unique<ReplaceRun>(buffer, context_.get(), settings_.get(), options_,
                                        replacement, from, to);
    return true;
}

ReplaceSlice SearchSession::replace_run_slice(std::uint64_t max_matches, std::int64_t deadline_us) {
    return run_ == nullptr ? ReplaceSlice{0, true} : run_->slice(max_matches, deadline_us);
}

ReplaceAllResult SearchSession::end_replace_run() {
    ReplaceAllResult result;
    if (run_ == nullptr) {
        return result;
    }
    const std::unique_ptr<ReplaceRun> run = std::move(run_);
    places_only_.reset();
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_.get());
    gtk_text_buffer_end_user_action(buffer);
    result.count = run->count();
    result.gave_up = run->gave_up();
    result.disturbed = run->disturbed();
    if (result.count > 0) {
        GtkTextIter start;
        gtk_text_buffer_get_iter_at_offset(buffer, &start, run->from());
        GtkTextIter end;
        gtk_text_buffer_get_iter_at_offset(buffer, &end, run->to());
        gtk_text_buffer_select_range(buffer, &end, &start);
        set_search_text(); // the run had switched the search off
    }
    return result;
}

bool SearchSession::refuses(const std::string& replacement) const {
    return error_.has_value() || replacement_error(options_, replacement).has_value();
}

void SearchSession::set_on_count_changed(std::function<void()> callback) {
    on_count_changed_ = std::move(callback);
}

void SearchSession::count_changed() {
    if (on_count_changed_) {
        std::function<void()> callback = on_count_changed_;
        callback();
    }
}

} // namespace vermilion::ui
