// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Keeps the places of a merge where their lines are.

#include "flow/merge_places.h"

#include <glib.h>

#include <algorithm>
#include <limits>
#include <utility>

#include "core/diff_source.h"
#include "core/text_lines.h"

namespace vermilion {

void MergePlaces::set(std::shared_ptr<const std::string> theirs, const std::string& text,
                      const std::vector<DiffPlace>& places) {
    State state;
    state.theirs = std::move(theirs);
    std::vector<MergeEdit> lines;
    for (const DiffPlace& place : places) {
        state.lines.push_back(LineSpan{place.a_begin, place.a_end});
        lines.push_back(MergeEdit{place.b_begin, place.b_end, std::string()});
    }
    for (const TextEdit& at : edits_in_characters(text, lines)) {
        state.places.push_back(CharacterSpan{at.begin, at.end});
    }
    restore(state);
}

void MergePlaces::clear() {
    drop(0, spots_.size());
    theirs_.reset();
}

void MergePlaces::drop(std::size_t first, std::size_t last) {
    spots_.erase(spots_.begin() + static_cast<std::ptrdiff_t>(first),
                 spots_.begin() + static_cast<std::ptrdiff_t>(last));
    if (spots_.empty()) {
        changes_.reset();
    }
}

// Both ends stay before what is typed at them: a line typed at the start of the place is in it, one
// typed right below it is not.
void MergePlaces::changing(int at, int removed, int added) {
    const auto moved = [&](int place) {
        return place > at + removed ? place - removed + added : std::min(place, at);
    };
    for (Spot& spot : spots_) {
        spot.begin = moved(spot.begin);
        spot.end = moved(spot.end);
    }
}

std::vector<MergePlaces::Group> MergePlaces::groups(const std::string& text) const {
    const State here = state();
    const std::vector<LineSpan> lines = lines_of_spans(text, here.places);
    std::vector<Group> found;
    for (std::size_t i = 0; i < spots_.size(); ++i) {
        const LineSpan& theirs = spots_[i].theirs;
        if (!found.empty() && lines[i].begin < found.back().place.b_end) {
            Group& joined = found.back();
            joined.place.a_end = theirs.end;
            joined.place.b_end = std::max(joined.place.b_end, lines[i].end);
            joined.last = i + 1;
            continue;
        }
        found.push_back(
            Group{DiffPlace{theirs.begin, theirs.end, lines[i].begin, lines[i].end}, i, i + 1});
    }
    return found;
}

std::vector<DiffPlace> MergePlaces::now(const std::string& text) const {
    std::vector<DiffPlace> places;
    if (!spots_.empty()) {
        for (const Group& group : groups(text)) {
            places.push_back(group.place);
        }
    }
    return places;
}

std::size_t MergePlaces::undecided(const std::string& text) const {
    if (spots_.empty()) {
        return 0;
    }
    const DiffSide mine =
        side_from_text(text, TextFormat{}, false, std::numeric_limits<std::uint64_t>::max());
    const std::vector<std::size_t> mine_starts = line_starts(mine.text);
    const std::vector<std::size_t> their_starts = line_starts(*theirs_);
    std::size_t count = 0;
    for (const Group& group : groups(text)) {
        const DiffPlace& place = group.place;
        if (mine.problem != SideProblem::None ||
            lines_of(*theirs_, their_starts, place.a_begin, place.a_end) !=
                lines_of(mine.text, mine_starts, place.b_begin, place.b_end)) {
            ++count;
        }
    }
    return count;
}

void MergePlaces::decide(const std::string& text, std::size_t index) {
    const std::vector<Group> all = spots_.empty() ? std::vector<Group>{} : groups(text);
    if (index < all.size()) {
        drop(all[index].first, all[index].last);
    }
}

MergePlaces::State MergePlaces::state() const {
    State state;
    state.theirs = theirs_;
    for (const Spot& spot : spots_) {
        state.lines.push_back(spot.theirs);
        state.places.push_back(CharacterSpan{static_cast<std::size_t>(spot.begin),
                                             static_cast<std::size_t>(spot.end)});
    }
    return state;
}

void MergePlaces::follow(const State& before, const TextEdit& edit,
                         std::optional<std::size_t> their_end) {
    State after = before;
    const auto come = static_cast<std::size_t>(
        g_utf8_strlen(edit.text.c_str(), static_cast<gssize>(edit.text.size())));
    for (std::size_t i = 0; i < after.places.size(); ++i) {
        CharacterSpan& place = after.places[i];
        const bool later = !their_end || after.lines[i].begin >= *their_end;
        if (place.begin >= edit.end && later) {
            place.begin = place.begin - edit.end + edit.begin + come;
            place.end = place.end - edit.end + edit.begin + come;
        } else if (place.end > edit.begin) { // the edit is in it
            place.begin = std::min(place.begin, edit.begin);
            place.end = std::max(place.end, edit.end) - edit.end + edit.begin + come;
        }
    }
    restore(after);
}

void MergePlaces::restore(const State& state) {
    clear();
    theirs_ = state.theirs;
    const auto size = static_cast<std::size_t>(text_.characters());
    for (std::size_t i = 0; i < state.places.size(); ++i) {
        spots_.push_back(Spot{state.lines[i],
                              static_cast<int>(std::min(state.places[i].begin, size)),
                              static_cast<int>(std::min(state.places[i].end, size))});
    }
    if (!spots_.empty()) {
        changes_ =
            text_.listen([this](int at, int removed, int added) { changing(at, removed, added); });
    }
}

} // namespace vermilion
