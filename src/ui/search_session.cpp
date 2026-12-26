// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A search over one text buffer: options, count and position, Find Next and Previous, Replace.

#include "ui/search_session.h"

#include <algorithm>
#include <cstddef>

#include "core/search_replacement.h"
#include "ui/gtkx/string.h"
#include "ui/hidden_text.h"
#include "ui/search_marks.h"

namespace vermilion::ui {

namespace {

// Plain text in a document of at most this many characters is found on the main loop: that takes
// a few milliseconds.
constexpr int kSmall = 1000000;

// How long the search of a larger document waits for the next letter.
constexpr unsigned kPauseMs = 400;

// How many matches a row of edits may move before the list goes: an Undo of thousands of edits
// would move thousands of matches with each of them.
constexpr std::size_t kMoves = 5000000;

GtkTextIter iter_at(GtkTextBuffer* buffer, int offset) {
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_offset(buffer, &at, offset);
    return at;
}

std::size_t byte_of(const std::string& text, int offset) {
    return static_cast<std::size_t>(g_utf8_offset_to_pointer(text.c_str(), offset) - text.c_str());
}

enum class Went {
    Found,
    Nowhere,
    TooFar, // it would take longer than there is time
};

// Goes to the next match that has a character, until `end_us` at most.
Went go_on(PatternWalk& walk, std::int64_t end_us) {
    constexpr unsigned kLookEvery = 1024;
    const auto late = [end_us] { return g_get_monotonic_time() >= end_us; };
    walk.ask(late);
    for (unsigned count = 1; walk.next(); ++count) {
        if (walk.end() > walk.start()) {
            return Went::Found;
        }
        if (count % kLookEvery == 0 && late()) { // places without a character, one after the other
            return Went::TooFar;
        }
    }
    return walk.stopped() ? Went::TooFar : Went::Nowhere;
}

} // namespace

SearchSession::SearchSession(GtkSourceBuffer* buffer)
    : buffer_(gtkx::ObjectPtr<GtkSourceBuffer>::ref(buffer)),
      inserting_(gtkx::connect<void(GtkTextBuffer*, GtkTextIter*, const char*, int)>(
          buffer, "insert-text",
          [this](GtkTextBuffer*, GtkTextIter* at, const char* text, int bytes) {
              on_edit(gtk_text_iter_get_offset(at), 0,
                      static_cast<int>(g_utf8_strlen(text, bytes)));
          })),
      deleting_(gtkx::connect<void(GtkTextBuffer*, GtkTextIter*, GtkTextIter*)>(
          buffer, "delete-range", [this](GtkTextBuffer*, GtkTextIter* start, GtkTextIter* end) {
              const int from = gtk_text_iter_get_offset(start);
              const int to = gtk_text_iter_get_offset(end);
              on_edit(std::min(from, to), std::abs(to - from), 0);
          })) {
    show_search_marks(GTK_TEXT_BUFFER(buffer), &matches_);
}

SearchSession::~SearchSession() {
    on_count_changed_ = nullptr;
    on_found_later_ = nullptr;
    end_replace_run();
    show_search_marks(GTK_TEXT_BUFFER(buffer_.get()), nullptr);
}

std::string SearchSession::text() const {
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_.get());
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    return gtkx::take_string(gtk_text_buffer_get_text(buffer, &start, &end, TRUE));
}

void SearchSession::set_options(const SearchOptions& options) {
    options_ = options;
    error_ = pattern_error(options);
    plan_.reset();
    later_.reset();
    matches_.clear();
    places_ = false;
    gave_up_ = false;
    show_search_marks(GTK_TEXT_BUFFER(buffer_.get()), &matches_);
    if (active()) {
        scan_soon(0);
        return;
    }
    soon_.stop();
    scope_.reset();
    known_ = true;
    count_changed();
}

// Makes the list again, a moment later: an edit is often one of many.
void SearchSession::scan_soon(unsigned wait_ms) {
    known_ = false;
    scope_.reset();
    soon_.start(wait_ms, [this] { scan(); });
}

void SearchSession::scan() {
    std::string whole = text();
    if (!options_.regex && whole.size() <= kSmall) {
        take(find_text_matches(options_, std::move(whole), nullptr));
        return;
    }
    scope_ = std::make_unique<BackgroundScope>();
    auto shared = std::make_shared<std::string>(std::move(whole));
    scope_->run<TextMatches>(
        [options = options_, shared](const CancelCheck& cancelled) {
            return find_text_matches(options, std::move(*shared), cancelled);
        },
        [this](TextMatches made) { take(std::move(made)); }, BackgroundPriority::Normal);
}

void SearchSession::take(TextMatches made) {
    matches_ = std::move(made.found);
    drop_matches_in(matches_, hidden_ranges(GTK_TEXT_BUFFER(buffer_.get())));
    places_ = made.places;
    gave_up_ = made.gave_up;
    known_ = true;
    soon_.stop();
    show_search_marks(GTK_TEXT_BUFFER(buffer_.get()), &matches_);
    go_on_later();
    count_changed();
}

// The search that had to wait for the list.
void SearchSession::go_on_later() {
    if (!later_) {
        return;
    }
    const Later later = *later_;
    later_.reset();
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_selection_bounds(GTK_TEXT_BUFFER(buffer_.get()), &start, &end);
    if (gtk_text_iter_get_offset(&start) != later.start ||
        gtk_text_iter_get_offset(&end) != later.end) {
        return; // the person has gone somewhere else
    }
    const FindResult result = find(later.forward);
    if (on_found_later_) {
        const std::function<void(const FindResult&)> callback = on_found_later_;
        callback(result);
    }
}

FindResult SearchSession::find_later(bool forward) {
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_selection_bounds(GTK_TEXT_BUFFER(buffer_.get()), &start, &end);
    later_ = Later{forward, gtk_text_iter_get_offset(&start), gtk_text_iter_get_offset(&end)};
    FindResult result;
    result.later = true;
    result.forward = forward;
    return result;
}

// The list now, for Find: false when it takes longer than a moment, and is still being made.
bool SearchSession::scan_at_once() {
    if (known_) {
        return true;
    }
    const std::int64_t end = g_get_monotonic_time() + moment_us_;
    TextMatches made =
        find_text_matches(options_, text(), [end] { return g_get_monotonic_time() >= end; });
    if (made.stopped) {
        return false;
    }
    scope_.reset();
    later_.reset(); // the search that asks now takes its place
    take(std::move(made));
    return true;
}

bool SearchSession::searching() const {
    return active() && !known_;
}

int SearchSession::count() const {
    if (!active() || run_ != nullptr) {
        return 0;
    }
    return known_ ? static_cast<int>(matches_.size()) : -1;
}

// Before the text changes. The highlights stay on their words until the new list is there.
void SearchSession::on_edit(int at, int removed, int added) {
    if (run_ != nullptr) {
        run_->edited();
        return;
    }
    if (!replacing_) {
        plan_.reset();
    }
    if (!active()) {
        return;
    }
    later_.reset();
    moved_ += matches_.size();
    if (moved_ > kMoves) {
        matches_.clear();
    }
    if (!moved_soon_.pending()) {
        moved_soon_.start(0, [this] { moved_ = 0; });
    }
    move_matches(matches_, at, removed, added);
    const bool small = gtk_text_buffer_get_char_count(GTK_TEXT_BUFFER(buffer_.get())) <= kSmall;
    scan_soon(small ? 0 : kPauseMs);
}

bool SearchSession::places_only() const {
    return active() && options_.regex && known_ && matches_.empty() && places_;
}

int SearchSession::position() const {
    if (!active()) {
        return 0;
    }
    GtkTextIter start;
    GtkTextIter end;
    if (!gtk_text_buffer_get_selection_bounds(GTK_TEXT_BUFFER(buffer_.get()), &start, &end)) {
        return 0;
    }
    return known_ ? match_number(matches_, gtk_text_iter_get_offset(&start),
                                 gtk_text_iter_get_offset(&end))
                  : -1;
}

bool SearchSession::gave_up() const {
    return active() && gave_up_;
}

FindResult SearchSession::find_next() {
    return find(true);
}

FindResult SearchSession::find_previous() {
    return find(false);
}

SearchSession::Next SearchSession::next_match(int at, bool forward) {
    if (!scan_at_once()) {
        return next_match_slowly(at, forward);
    }
    return Next{forward ? first_match_from(matches_, at) : last_match_before(matches_, at)};
}

// Without the list: from the place on, and back from it in steps that grow.
SearchSession::Next SearchSession::next_match_slowly(int at, bool forward) const {
    const std::string whole = text();
    if (forward) {
        PatternWalk walk(options_, whole, byte_of(whole, at));
        const Went went = go_on(walk, g_get_monotonic_time() + moment_us_);
        return went == Went::Found ? Next{TextMatch{walk.start(), walk.end()}}
                                   : Next{std::nullopt, went == Went::TooFar};
    }
    const std::int64_t end = g_get_monotonic_time() + moment_us_;
    for (int step = 10000;; step *= 4) {
        const int from = step < at ? at - step : 0;
        std::optional<TextMatch> last;
        PatternWalk walk(options_, whole, byte_of(whole, from));
        Went went = go_on(walk, end);
        while (went == Went::Found && walk.end() <= at && g_get_monotonic_time() < end) {
            last = TextMatch{walk.start(), walk.end()};
            went = go_on(walk, end);
        }
        if (went == Went::TooFar || g_get_monotonic_time() >= end) {
            return Next{std::nullopt, true};
        }
        if (last || from == 0) {
            return Next{last};
        }
    }
}

void SearchSession::select(const TextMatch& match, bool cursor_at_end) {
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_.get());
    const GtkTextIter cursor = iter_at(buffer, cursor_at_end ? match.end : match.start);
    const GtkTextIter other = iter_at(buffer, cursor_at_end ? match.start : match.end);
    gtk_text_buffer_select_range(buffer, &cursor, &other);
}

FindResult SearchSession::find(bool forward) {
    FindResult result;
    result.forward = forward;
    if (!active()) {
        return result;
    }
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_.get());
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_selection_bounds(buffer, &start, &end);
    Next next = next_match(gtk_text_iter_get_offset(forward ? &end : &start), forward);
    if (!next.match && !next.later) {
        next = next_match(forward ? 0 : gtk_text_buffer_get_char_count(buffer), forward);
        result.wrapped = next.match.has_value();
    }
    if (next.later) {
        return find_later(forward);
    }
    if (next.match) {
        result.found = true;
        select(*next.match, forward);
    }
    return result;
}

// The plan that begins with the match [start, end); null when that is none.
std::unique_ptr<SearchSession::Plan> SearchSession::plan_for(int start, int end) {
    if (start == end || (scan_at_once() && match_number(matches_, start, end) == 0)) {
        return nullptr;
    }
    std::string whole = text();
    const std::size_t from = byte_of(whole, start);
    auto plan = std::make_unique<Plan>(options_, std::move(whole), from);
    const bool here = go_on(plan->walk, g_get_monotonic_time() + moment_us_) == Went::Found &&
                      plan->walk.start() == start && plan->walk.end() == end;
    return here ? std::move(plan) : nullptr;
}

// The next match is the next one of the text as it was before the first Replace: in the changed
// text the replacement could be part of a new one, and matches that touch would pair up anew.
ReplaceResult SearchSession::replace(const std::string& replacement) {
    ReplaceResult result;
    if (refuses(replacement)) {
        result.refused = true;
        return result;
    }
    if (!active()) {
        return result;
    }
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_.get());
    GtkTextIter first;
    GtkTextIter last;
    gtk_text_buffer_get_selection_bounds(buffer, &first, &last);
    const int start = gtk_text_iter_get_offset(&first);
    const int end = gtk_text_iter_get_offset(&last);
    if (plan_ == nullptr || plan_->walk.start() + plan_->shift != start ||
        plan_->walk.end() + plan_->shift != end) {
        plan_ = plan_for(start, end);
    }
    if (plan_ == nullptr) {
        result.next = find(true);
        return result;
    }
    const std::string with = plan_->walk.expand(replacement);
    const int before = gtk_text_buffer_get_char_count(buffer);
    replacing_ = true;
    gtk_text_buffer_begin_user_action(buffer);
    gtk_text_buffer_delete(buffer, &first, &last);
    gtk_text_buffer_insert(buffer, &first, with.data(), static_cast<int>(with.size()));
    gtk_text_buffer_end_user_action(buffer);
    replacing_ = false;
    gtk_text_buffer_place_cursor(buffer, &first);
    result.replaced = true;
    const Went went =
        plan_ != nullptr ? go_on(plan_->walk, g_get_monotonic_time() + moment_us_) : Went::Nowhere;
    if (went == Went::Found) {
        plan_->shift += gtk_text_buffer_get_char_count(buffer) - before;
        select(TextMatch{plan_->walk.start() + plan_->shift, plan_->walk.end() + plan_->shift},
               true);
        result.next.found = true;
        return result;
    }
    plan_.reset();
    const Next top = went == Went::TooFar ? Next{std::nullopt, true} : next_match(0, true);
    if (top.later) {
        result.next = find_later(true);
    } else if (top.match) {
        select(*top.match, true);
        result.next.found = true;
        result.next.wrapped = true;
    }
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
    plan_.reset();
    later_.reset();
    soon_.stop();
    scope_.reset();
    known_ = true;
    matches_.clear();
    show_search_marks(buffer, &matches_);
    gtk_text_buffer_begin_user_action(buffer);
    run_ = std::make_unique<ReplaceRun>(buffer, options_, replacement, from, to);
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
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(buffer_.get());
    gtk_text_buffer_end_user_action(buffer);
    result.count = run->count();
    result.gave_up = run->gave_up();
    result.disturbed = run->disturbed();
    if (result.count > 0) {
        select(TextMatch{run->from(), run->to()}, true);
    }
    scan_soon(0);
    return result;
}

bool SearchSession::refuses(const std::string& replacement) const {
    return error_.has_value() || replacement_error(options_, replacement).has_value();
}

void SearchSession::set_on_count_changed(std::function<void()> callback) {
    on_count_changed_ = std::move(callback);
}

void SearchSession::set_on_found_later(std::function<void(const FindResult&)> callback) {
    on_found_later_ = std::move(callback);
}

void SearchSession::count_changed() {
    if (on_count_changed_) {
        std::function<void()> callback = on_count_changed_;
        callback();
    }
}

} // namespace vermilion::ui
