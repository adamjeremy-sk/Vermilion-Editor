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
        Spot spot;
        spot.theirs = LineSpan{place.a_begin, place.a_end};
        state.spots.push_back(std::move(spot));
        lines.push_back(MergeEdit{place.b_begin, place.b_end, std::string()});
    }
    const std::vector<TextEdit> at = edits_in_characters(text, lines);
    for (std::size_t i = 0; i < at.size(); ++i) {
        state.spots[i].main.begin = static_cast<int>(at[i].begin);
        state.spots[i].main.end = static_cast<int>(at[i].end);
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

// Both ends stay before what is typed at them: what is typed at the start of the place is in it
// (but see Settle::look()), a line typed right below it is not. What comes in the place of its
// lines, and of no others, is in it.
void MergePlaces::changing(Part& part, bool& unsure, int at, int removed, int added) {
    const int behind = at + removed;
    if (part.end < at) {
        return;
    }
    part.touched = part.touched || part.begin <= behind;
    const bool empty = part.begin == part.end;
    if (part.begin >= at && part.end <= behind && removed > 0 && !empty) { // all of it
        const bool same = part.begin == at && part.end == behind;
        part.gone = true;
        if (added == removed && !same) {
            part.loose = true; // each character may have become another one
            return;
        }
        unsure = unsure || (added > 0 && !same);
        part.from += part.begin - at;
        part.begin = at;
        part.end = same ? at + added : at;
    } else if (empty && part.lines && part.begin == at && removed == 0) {
        part.end = at + added;
        part.loose = true;
    } else {
        const auto moved = [&](int place) {
            return place > behind ? place - removed + added : std::min(place, at);
        };
        part.begin = moved(part.begin);
        part.end = moved(part.end);
    }
}

void MergePlaces::changing(int at, int removed, int added) {
    const int behind = at + removed;
    came_from_ = changed_ ? std::min(came_from_, at) : at;
    came_to_ = changed_ && came_to_ > behind ? came_to_ - removed + added : at + added;
    changed_ = true;
    took_ = took_ || removed > 0;
    for (Spot& spot : spots_) {
        changing(spot.main, spot.unsure, at, removed, added);
        for (Part& part : spot.apart) {
            changing(part, spot.unsure, at, removed, added);
        }
        for (Lost& lost : spot.lost) {
            lost.at = lost.at > behind ? lost.at - removed + added : std::min(lost.at, at);
        }
    }
}

// The most places whose lines follow one another as in the file are shown. The others are out of
// order with one of them, and that one with them.
MergePlaces::Order MergePlaces::order() const {
    const std::size_t count = spots_.size();
    Order order{std::vector<char>(count, 1), std::vector<char>(count, 0)};
    int most = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const Part& part = spots_[i].main;
        if (part.begin < part.end) {
            order.crossed[i] = part.begin < most ? 1 : 0;
            most = std::max(most, part.end);
        }
    }
    int least = text_.characters();
    for (std::size_t i = count; i-- > 0;) {
        const Part& part = spots_[i].main;
        if (part.begin < part.end) {
            order.crossed[i] = order.crossed[i] != 0 || part.end > least ? 1 : 0;
            least = std::min(least, part.begin);
        }
    }
    if (std::none_of(order.crossed.begin(), order.crossed.end(), [](char c) { return c != 0; })) {
        return order;
    }
    std::vector<std::size_t> last; // of the best row of each length, the one that ends first
    std::vector<std::size_t> before(count, count);
    for (std::size_t i = 0; i < count; ++i) {
        const Part& part = spots_[i].main;
        if (part.begin == part.end) {
            continue;
        }
        order.shown[i] = 0;
        const auto place =
            std::upper_bound(last.begin(), last.end(), part.begin,
                             [this](int at, std::size_t of) { return at < spots_[of].main.end; });
        before[i] = place == last.begin() ? count : *(place - 1);
        if (place == last.end()) {
            last.push_back(i);
        } else if (part.end < spots_[*place].main.end) {
            *place = i;
        }
    }
    for (std::size_t i = last.empty() ? count : last.back(); i < count; i = before[i]) {
        order.shown[i] = 1;
    }
    return order;
}

std::vector<MergePlaces::Group> MergePlaces::groups(const std::string& text) {
    settle();
    const Order in = order();
    // One that cannot be shown where it stands is an empty one between its neighbours.
    std::vector<CharacterSpan> places(spots_.size());
    int next = text_.characters();
    for (std::size_t i = spots_.size(); i-- > 0;) {
        const Part& part = spots_[i].main;
        const bool here = in.shown[i] != 0 && part.begin < part.end;
        places[i].begin = static_cast<std::size_t>(std::min(part.begin, next));
        places[i].end = here ? static_cast<std::size_t>(part.end) : places[i].begin;
        next = here ? part.begin : next;
    }
    for (std::size_t i = 1; i < places.size(); ++i) {
        places[i].begin = std::max(places[i].begin, places[i - 1].end);
        places[i].end = std::max(places[i].end, places[i].begin);
    }
    const std::vector<LineSpan> lines = lines_of_spans(text, places);
    std::vector<Group> found;
    for (std::size_t i = 0; i < spots_.size(); ++i) {
        const Spot& spot = spots_[i];
        const bool unsure = spot.unsure || !spot.apart.empty() || in.crossed[i] != 0;
        if (!found.empty() && lines[i].begin < found.back().place.b_end) {
            Group& joined = found.back();
            joined.place.a_end = spot.theirs.end;
            joined.place.b_end = std::max(joined.place.b_end, lines[i].end);
            joined.last = i + 1;
            joined.unsure = joined.unsure || unsure;
            continue;
        }
        found.push_back(
            Group{DiffPlace{spot.theirs.begin, spot.theirs.end, lines[i].begin, lines[i].end}, i,
                  i + 1, unsure});
    }
    return found;
}

std::vector<DiffPlace> MergePlaces::now(const std::string& text) {
    std::vector<DiffPlace> places;
    if (!spots_.empty()) {
        for (const Group& group : groups(text)) {
            places.push_back(group.place);
        }
    }
    return places;
}

std::size_t MergePlaces::undecided(const std::string& text) {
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
        if (group.unsure || mine.problem != SideProblem::None ||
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

MergePlaces::State MergePlaces::state() {
    settle();
    return State{theirs_, spots_};
}

void MergePlaces::follow(const State& before, const TextEdit& edit,
                         std::optional<std::size_t> their_end) {
    State after = before;
    const auto begin = static_cast<int>(edit.begin);
    const auto end = static_cast<int>(edit.end);
    const int behind =
        begin +
        static_cast<int>(g_utf8_strlen(edit.text.c_str(), static_cast<gssize>(edit.text.size())));
    for (Spot& spot : after.spots) {
        const bool later = !their_end || spot.theirs.begin >= *their_end;
        const auto follow = [&](Part& part) {
            if (part.begin > end || (part.begin == end && later)) {
                part.begin += behind - end;
                part.end += behind - end;
            } else if (part.end > begin) { // the edit is in it
                part.begin = std::min(part.begin, begin);
                part.end = std::max(part.end, end) - end + behind;
            }
        };
        follow(spot.main);
        std::for_each(spot.apart.begin(), spot.apart.end(), follow);
        for (Lost& lost : spot.lost) {
            lost.at = lost.at > end ? lost.at + behind - end : std::min(lost.at, begin);
        }
    }
    restore(after);
}

void MergePlaces::restore(const State& state) {
    clear();
    theirs_ = state.theirs;
    spots_ = state.spots;
    const int size = text_.characters();
    const auto fit = [size](Part& part) {
        part.begin = std::min(part.begin, size);
        part.end = std::min(part.end, size);
        part.touched = true;
    };
    for (Spot& spot : spots_) {
        fit(spot.main);
        std::for_each(spot.apart.begin(), spot.apart.end(), fit);
    }
    changed_ = false;
    took_ = false;
    settle();
    if (!spots_.empty()) {
        changes_ =
            text_.listen([this](int at, int removed, int added) { changing(at, removed, added); });
    }
}

} // namespace vermilion
