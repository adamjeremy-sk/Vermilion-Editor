// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Keeps the places of a merge where their lines are.

#include "flow/merge_places.h"

#include <glib.h>

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <string_view>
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
        state.spots[i].begin = static_cast<int>(at[i].begin);
        state.spots[i].end = static_cast<int>(at[i].end);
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
// typed right below it is not. What comes in the place of its lines, and of no others, is in it.
void MergePlaces::changing(int at, int removed, int added) {
    const int gone = at + removed;
    came_from_ = changed_ ? std::min(came_from_, at) : at;
    came_to_ = changed_ && came_to_ > gone ? came_to_ - removed + added : at + added;
    changed_ = true;
    took_ = took_ || removed > 0;
    const auto moved = [&](int place) {
        return place > gone ? place - removed + added : std::min(place, at);
    };
    for (Spot& spot : spots_) {
        if (spot.end < at) {
            continue;
        }
        spot.touched = spot.touched || spot.begin <= gone;
        const bool empty = spot.begin == spot.end;
        if (spot.begin >= at && spot.end <= gone && removed > 0 && !empty) { // all of it
            const bool same = spot.begin == at && spot.end == gone;
            spot.away = true;
            if (added == removed && !same) {
                continue; // each character may have become another one
            }
            spot.unsure = spot.unsure || (added > 0 && !same);
            spot.from += spot.begin - at;
            spot.begin = at;
            spot.end = same ? at + added : at;
        } else if (empty && spot.away && spot.begin == at && removed == 0) {
            spot.end = at + added;
        } else {
            spot.begin = moved(spot.begin);
            spot.end = moved(spot.end);
        }
    }
}

bool MergePlaces::whole(const Spot& spot) const {
    return text_.starts_line(spot.begin) &&
           (spot.end == text_.characters() || text_.starts_line(spot.end));
}

void MergePlaces::settle() {
    misses_ = 0;
    for (std::size_t i = 0; i < spots_.size(); ++i) {
        Spot& spot = spots_[i];
        if (!spot.touched && !(spot.away && changed_)) {
            continue;
        }
        const bool had = spot.lines != nullptr && !spot.lines->empty();
        const bool own = spot.touched;
        spot.touched = false;
        if (had && changed_ && (spot.away || !whole(spot))) {
            // One letter typed elsewhere is not what was taken away.
            if (own || came_to_ - came_from_ > 1) {
                int to = text_.characters();
                for (std::size_t k = i + 1; k < spots_.size(); ++k) {
                    if (!spots_[k].away) {
                        to = spots_[k].begin;
                        break;
                    }
                }
                if (find_lines(spot, i == 0 ? 0 : spots_[i - 1].end, to)) {
                    continue;
                }
            }
        }
        if (i > 0 && spot.begin == spot.end && spot.begin < spots_[i - 1].end) {
            spot.begin = spot.end = spots_[i - 1].end; // in order
        }
        if (had && took_ && !spot.away && whole(spot)) { // a line moved over it is not of it
            const int size = static_cast<int>(
                g_utf8_strlen(spot.lines->data(), static_cast<gssize>(spot.lines->size())));
            const int begin = spot.end - size;
            if (begin > spot.begin && text_.starts_line(begin) &&
                text_.piece(begin, spot.end) == *spot.lines) {
                spot.begin = begin;
            }
        }
        if (spot.begin < spot.end && whole(spot)) {
            spot.lines = std::make_shared<const std::string>(text_.piece(spot.begin, spot.end));
            spot.away = spot.unsure = false;
            spot.from = 0;
        } else if (had) {
            spot.away = true;
        }
    }
    changed_ = false;
    took_ = false;
}

// Looks for the lines of the spot in what was put in, between two places of the document: first
// where they were in what was taken away with them, then beside that, the nearest ones.
bool MergePlaces::find_lines(Spot& spot, int from, int to) {
    constexpr int kMostMisses = 50; // each may read the whole text
    std::string_view body = *spot.lines;
    if (body.back() == '\n') {
        body.remove_suffix(1);
    }
    const auto size =
        static_cast<int>(g_utf8_strlen(body.data(), static_cast<gssize>(body.size())));
    const int all = text_.characters();
    // The break behind the last line may be there or not: a last line of the text has none.
    const auto are_at = [&](int at) {
        const int end = at + size;
        return at >= came_from_ && end <= came_to_ && text_.starts_line(at) &&
               (end == all ? size > 0 : text_.starts_line(end + 1));
    };
    const auto take = [&](int at) {
        if (at < from || at + size > to) {
            spot.unsure = true; // they stand behind another place now
            return false;
        }
        spot.begin = at;
        spot.end = std::min(at + size + 1, all);
        spot.lines = std::make_shared<const std::string>(text_.piece(spot.begin, spot.end));
        spot.away = spot.unsure = false;
        spot.from = 0;
        return true;
    };
    const int expected = spot.begin + spot.from;
    if (are_at(expected) && text_.piece(expected, expected + size) == body) {
        return take(expected);
    }
    if (size > came_to_ - came_from_ || misses_ >= kMostMisses) {
        spot.unsure = spot.unsure || misses_ >= kMostMisses;
        return false;
    }
    const std::string came = text_.piece(came_from_, came_to_);
    std::optional<int> nearest;
    int at = came_from_;
    std::size_t counted = 0;
    const auto distance = [&](int place) {
        const bool outside = place < from || place + size > to;
        return std::pair<bool, int>(outside, std::abs(place - expected));
    };
    for (std::size_t byte = came.find(body); byte != std::string::npos;
         byte = came.find(body, byte + 1)) {
        at += static_cast<int>(
            g_utf8_strlen(came.data() + counted, static_cast<gssize>(byte - counted)));
        counted = byte;
        if (are_at(at) && (!nearest || distance(at) < distance(*nearest))) {
            nearest = at;
        }
        if (byte >= came.size()) {
            break;
        }
    }
    if (!nearest) {
        ++misses_;
        return false;
    }
    return take(*nearest);
}

std::vector<MergePlaces::Group> MergePlaces::groups(const std::string& text) {
    settle();
    std::vector<CharacterSpan> places;
    for (const Spot& spot : spots_) {
        places.push_back(CharacterSpan{static_cast<std::size_t>(spot.begin),
                                       static_cast<std::size_t>(spot.end)});
    }
    const std::vector<LineSpan> lines = lines_of_spans(text, places);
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
        const bool unsure = std::any_of(spots_.begin() + static_cast<std::ptrdiff_t>(group.first),
                                        spots_.begin() + static_cast<std::ptrdiff_t>(group.last),
                                        [](const Spot& spot) { return spot.unsure; });
        if (unsure || mine.problem != SideProblem::None ||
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
        if (spot.begin >= end && later) {
            spot.begin += behind - end;
            spot.end += behind - end;
        } else if (spot.end > begin) { // the edit is in it
            spot.begin = std::min(spot.begin, begin);
            spot.end = std::max(spot.end, end) - end + behind;
        }
    }
    restore(after);
}

void MergePlaces::restore(const State& state) {
    clear();
    theirs_ = state.theirs;
    spots_ = state.spots;
    const int size = text_.characters();
    for (Spot& spot : spots_) {
        spot.begin = std::min(spot.begin, size);
        spot.end = std::min(spot.end, size);
        spot.touched = true;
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
