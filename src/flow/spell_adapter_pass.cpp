// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// SpellAdapter's pass over the text: the next piece, its main-thread half, its worker half, and
// its result.

#include "flow/spell_adapter.h"

#include <glib.h>

#include <algorithm>
#include <ctime>
#include <utility>

namespace vermilion {

namespace {

// How far a piece that ends inside a long line looks for a blank to end at.
constexpr int kBlankSearchChars = 4096;

// How long one step reads the text for its classes, in microseconds.
constexpr std::int64_t kReadStepUs = 8000;

// The processor time the calling thread has used, in microseconds.
std::int64_t thread_time_us() {
    timespec now{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
    return static_cast<std::int64_t>(now.tv_sec) * 1000000 + now.tv_nsec / 1000;
}

} // namespace

void SpellAdapter::schedule(unsigned delay_ms) {
    if (on_) {
        step_timer_.start(delay_ms, [this] { step(); });
    }
}

void SpellAdapter::step() {
    if (!on_ || piece_.has_value() || edit_pause_.pending()) {
        return; // the piece's result, or the pause's end, schedules the next step
    }
    if (busy_ && busy_()) {
        schedule(kBusyWaitMs);
        return;
    }
    const std::int64_t began = thread_time_us();
    const std::optional<int> from =
        checker_.language_for(own_language_).empty() ? std::nullopt : next_piece();
    if (!from.has_value()) {
        settled_ = true; // all checked, or no dictionary to check with
        return;
    }
    const PlaceRange range{*from, end_of_piece(*from)};
    if (!view_->read_to(range.to, kReadStepUs)) {
        note_step(began);
        schedule(0); // the reading came some way; on with the next step
        return;
    }
    send(range);
    note_step(began);
}

// The first unchecked text in view, else after the view, else before it.
std::optional<int> SpellAdapter::next_piece() const {
    const PlaceRange seen = view_->in_view();
    std::optional<int> next = first_unchecked(seen.from, seen.to);
    if (!next.has_value()) {
        next = first_unchecked(seen.to, text_->characters());
    }
    return next.has_value() ? next : first_unchecked(0, seen.from);
}

// The first place from `from` on and before `to` that is in no checked range.
std::optional<int> SpellAdapter::first_unchecked(int from, int to) const {
    std::optional<PlaceRange> checked = checked_.ending_after(from);
    while (checked.has_value() && checked->from <= from) {
        from = checked->to;
        checked = checked_.ending_after(from); // a deletion can make two of them touch
    }
    return from < to ? std::optional(from) : std::nullopt;
}

// From `from`, about kPieceChars characters: to the next blank or line end when the cut falls
// inside a line (no further than kBlankSearchChars), and never into checked text.
int SpellAdapter::end_of_piece(int from) const {
    const int last = text_->characters();
    int end = std::min(from + kPieceChars, last);
    if (end < last && !text_->starts_line(end)) {
        const std::string ahead = text_->piece(end, std::min(end + kBlankSearchChars, last));
        const char* const stop = ahead.c_str() + ahead.size();
        for (const char* at = ahead.c_str(); at < stop && !g_unichar_isspace(g_utf8_get_char(at));
             at = g_utf8_next_char(at)) {
            ++end;
        }
    }
    const std::optional<PlaceRange> checked = checked_.ending_after(from);
    return checked.has_value() ? std::min(end, checked->from) : end;
}

// The main thread's half: the regions and the text, then the worker's half. The worker gets only
// copies and shared values that are never changed (the words, the pool).
void SpellAdapter::send(PlaceRange range) {
    Piece piece;
    piece.range = range;
    piece.generation = generation_;
    piece_ = piece;
    std::vector<CharRange> regions = view_->checked_regions(range.from, range.to);
    std::string slice = text_->piece(range.from, range.to);
    const SpellRules rules = view_->rules();
    const std::string language = checker_.language_for(own_language_);
    std::shared_ptr<const SpellWords> words = checker_.words();
    std::shared_ptr<SpellPool> pool = checker_.pool();
    // The part in view goes to GIO's worker threads at the normal priority, so a busy machine does
    // not keep it waiting; the rest goes to a thread in the idle class.
    const BackgroundPriority priority =
        in_view(range) ? BackgroundPriority::Normal : BackgroundPriority::Low;
    jobs_.run<Found>(
        [slice = std::move(slice), regions = std::move(regions), rules, language, words,
         pool](const CancelCheck& cancelled) {
            Found found;
            SpellPool::Lease lease = pool->take(language);
            if (!lease) {
                found.dictionary = false;
                return found;
            }
            const auto known = [&lease, &words](std::string_view word) {
                return lease->knows(word, words->personal) || words->accepted.accepts(word);
            };
            found.misspelt = misspelt_in(slice, regions, rules, known, cancelled);
            return found;
        },
        [this](Found found) { receive(std::move(found)); }, priority);
}

// Back on the main loop: a result whose piece was touched, or whose stamp is old, is dropped (the
// piece stays unchecked); otherwise the piece's marks are replaced and it is checked.
void SpellAdapter::receive(Found found) {
    const std::int64_t began = thread_time_us();
    if (!piece_.has_value()) {
        return;
    }
    ++received_;
    const bool stale = piece_->touched || piece_->generation != generation_ || !on_;
    if (!stale) {
        const PlaceRange range = piece_->range;
        std::vector<PlaceRange> words;
        words.reserve(found.misspelt.size());
        for (const CharRange& word : found.misspelt) {
            words.push_back({range.from + static_cast<int>(word.begin),
                             range.from + static_cast<int>(word.end)});
        }
        misspelt_.put(range.from, range.to, words);
        checked_.cover(range.from, range.to);
        if (in_view(range)) {
            view_->draw();
        }
    }
    piece_.reset();
    note_step(began);
    if (found.dictionary || stale) {
        schedule(0);
    }
}

bool SpellAdapter::in_view(PlaceRange range) const {
    const PlaceRange seen = view_->in_view();
    return range.from <= seen.to && range.to >= seen.from;
}

void SpellAdapter::note_step(std::int64_t began) {
    longest_step_us_ = std::max(longest_step_us_, thread_time_us() - began);
}

} // namespace vermilion
