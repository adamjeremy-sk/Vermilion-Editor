// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A search over one text: options, count and position, Find Next and Previous, Replace.

#include "flow/search_session.h"

#include <glib.h>

#include <algorithm>
#include <cstddef>

#include "core/search_replacement.h"

namespace vermilion {

namespace {

// Plain text in a document of at most this many characters is found on the main loop: that takes
// a few milliseconds.
constexpr int kSmall = 1000000;

// How long the search of a larger document waits for the next letter.
constexpr unsigned kPauseMs = 400;

// How many matches a row of edits may move before the list goes: an Undo of thousands of edits
// would move thousands of matches with each of them.
constexpr std::size_t kMoves = 5000000;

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

SearchSession::SearchSession(EditedText& text, SearchView& view)
    : text_(text), view_(view),
      listener_(
          text.listen([this](int at, int removed, int added) { on_edit(at, removed, added); })) {
    view_.show_matches(&matches_);
}

SearchSession::~SearchSession() {
    on_count_changed_ = nullptr;
    on_found_later_ = nullptr;
    end_replace_run();
    view_.show_matches(nullptr);
}

void SearchSession::set_options(const SearchOptions& options) {
    options_ = options;
    error_ = pattern_error(options);
    plan_.reset();
    later_.reset();
    matches_.clear();
    places_ = false;
    gave_up_ = false;
    view_.show_matches(&matches_);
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
    std::string whole = text_.all();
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
    drop_matches_in(matches_, view_.hidden());
    places_ = made.places;
    gave_up_ = made.gave_up;
    known_ = true;
    soon_.stop();
    view_.show_matches(&matches_);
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
    const TextSelection selected = text_.selection();
    if (selected.start() != later.start || selected.end() != later.end) {
        return; // the person has gone somewhere else
    }
    const FindResult result = find(later.forward);
    if (on_found_later_) {
        const std::function<void(const FindResult&)> callback = on_found_later_;
        callback(result);
    }
}

FindResult SearchSession::find_later(bool forward) {
    const TextSelection selected = text_.selection();
    later_ = Later{forward, selected.start(), selected.end()};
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
        find_text_matches(options_, text_.all(), [end] { return g_get_monotonic_time() >= end; });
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
        run_->edited(at, removed, added);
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
    const bool small = text_.characters() <= kSmall;
    scan_soon(small ? 0 : kPauseMs);
}

bool SearchSession::places_only() const {
    return active() && options_.regex && known_ && matches_.empty() && places_;
}

int SearchSession::position() const {
    if (!active()) {
        return 0;
    }
    const TextSelection selected = text_.selection();
    if (selected.empty()) {
        return 0;
    }
    return known_ ? match_number(matches_, selected.start(), selected.end()) : -1;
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
    const std::string whole = text_.all();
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
    text_.select(cursor_at_end ? TextSelection{match.start, match.end}
                               : TextSelection{match.end, match.start});
}

FindResult SearchSession::find(bool forward) {
    FindResult result;
    result.forward = forward;
    if (!active()) {
        return result;
    }
    const TextSelection selected = text_.selection();
    Next next = next_match(forward ? selected.end() : selected.start(), forward);
    if (!next.match && !next.later) {
        next = next_match(forward ? 0 : text_.characters(), forward);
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
    std::string whole = text_.all();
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
    const int start = text_.selection().start();
    const int end = text_.selection().end();
    if (plan_ == nullptr || plan_->walk.start() + plan_->shift != start ||
        plan_->walk.end() + plan_->shift != end) {
        plan_ = plan_for(start, end);
    }
    if (plan_ == nullptr) {
        result.next = find(true);
        return result;
    }
    const std::string with = plan_->walk.expand(replacement);
    const int before = text_.characters();
    replacing_ = true;
    const std::unique_ptr<EditedText::Hush> hush = text_.hush();
    text_.begin_step();
    text_.replace(start, end, with);
    text_.end_step();
    replacing_ = false;
    const int longer = text_.characters() - before;
    text_.select({end + longer, end + longer});
    result.replaced = true;
    const Went went =
        plan_ != nullptr ? go_on(plan_->walk, g_get_monotonic_time() + moment_us_) : Went::Nowhere;
    if (went == Went::Found) {
        plan_->shift += longer;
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
    from = std::max(from, 0);
    to = std::min(to, text_.characters());
    if (from >= to) {
        return false;
    }
    plan_.reset();
    later_.reset();
    soon_.stop();
    scope_.reset();
    known_ = true;
    matches_.clear();
    view_.show_matches(&matches_);
    text_.begin_step();
    run_ = std::make_unique<ReplaceRun>(text_, options_, replacement, from, to);
    return true;
}

ReplaceSlice SearchSession::replace_run_slice(std::uint64_t max_matches, std::int64_t deadline_us) {
    if (run_ == nullptr) {
        return ReplaceSlice{0, true};
    }
    const std::unique_ptr<EditedText::Hush> hush = text_.hush();
    return run_->slice(max_matches, deadline_us);
}

ReplaceAllResult SearchSession::end_replace_run() {
    ReplaceAllResult result;
    if (run_ == nullptr) {
        return result;
    }
    const std::unique_ptr<ReplaceRun> run = std::move(run_);
    text_.end_step();
    result.count = run->count();
    result.gave_up = run->gave_up();
    result.disturbed = run->disturbed();
    result.cursor = run->cursor();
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

} // namespace vermilion
