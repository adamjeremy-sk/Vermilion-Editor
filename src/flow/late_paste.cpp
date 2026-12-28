// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Follows what was selected while a pasted text is on its way, and puts the text in its place.

#include "flow/late_paste.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "flow/code_edit_step.h"

namespace vermilion {

namespace {

// The pastes on their way, in the order in which they were asked for.
std::vector<LatePaste*>& on_their_way() {
    static std::vector<LatePaste*> places;
    return places;
}

} // namespace

std::string with_line_feeds(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    while (!text.empty()) {
        const std::size_t end = text.find('\r');
        out += text.substr(0, end);
        if (end == std::string_view::npos) {
            break;
        }
        out += '\n';
        text.remove_prefix(end + 1);
        if (!text.empty() && text.front() == '\n') {
            text.remove_prefix(1);
        }
    }
    return out;
}

LatePaste::LatePaste(EditedText& text, int at, std::function<bool()> editable)
    : text_(text), editable_(std::move(editable)), was_editable_(editable_()),
      characters_(text.characters()), at_(at), chosen_(characters_) {
    const TextSelection selected = text.selection();
    if (!selected.empty() && selected.start() <= at && at <= selected.end()) {
        at_ = selected.start();
        chosen_.put(selected.start(), selected.end(), {{selected.start(), selected.end()}});
    }
    listener_ =
        text.listen([this](int place, int removed, int added) { changing(place, removed, added); });
    on_their_way().push_back(this);
}

LatePaste::~LatePaste() {
    std::vector<LatePaste*>& places = on_their_way();
    places.erase(std::remove(places.begin(), places.end(), this), places.end());
}

void LatePaste::changing(int at, int removed, int added) {
    // Nobody but the program changes a text that cannot be edited, and the whole of it only when
    // its file is read again.
    if (removed > 0 && removed == characters_ && !editable_()) {
        replaced_ = true;
    }
    characters_ += added - removed;
    chosen_.changing(at, removed, added);
    if (added > 0) {
        chosen_.remove(at, at + added);
    }
    if (at < at_) {
        at_ = at + removed <= at_ ? at_ + added - removed : at;
    }
}

bool LatePaste::put_in(std::string_view pasted) {
    if (pasted.empty()) {
        return true;
    }
    if (!editable_()) {
        return !was_editable_;
    }
    const OneStep step(text_);
    while (const auto last = chosen_.starting_before(characters_)) {
        text_.replace(last->from, last->to, {});
    }
    const int at = replaced_ ? text_.selection().cursor : at_;
    const int before = text_.characters();
    text_.replace(at, at, with_line_feeds(pasted));
    end_ = at + text_.characters() - before;
    // Those that were asked for later and stand at the same place go behind it.
    const std::vector<LatePaste*>& places = on_their_way();
    for (auto other = std::find(places.begin(), places.end(), this); other != places.end();
         ++other) {
        if (*other != this && &(*other)->text_ == &text_ && (*other)->at_ == at) {
            (*other)->at_ = end_;
        }
    }
    return true;
}

} // namespace vermilion
