// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The page's part of the diff window's choices: the places that a merge left open, the edits of the
// choices, and the choices taken back.

#include <utility>

#include "flow/code_edit_step.h"
#include "ui/editor_page.h"
#include "ui/own_view.h"
#include "ui/view_typing.h"

namespace vermilion::ui {

bool EditorPage::places_hold() const {
    return !places_->empty() && merge_base() != nullptr && places_->theirs() == merge_base();
}

void EditorPage::note_places() {
    places_now_ = places_->state();
}

// The text is of another reading of its file now: a reload has come, or an Undo or a Redo has gone
// behind one, which always comes to the very text that was there when the reload came.
void EditorPage::change_epoch() {
    if (places_now_.places.empty()) {
        places_then_.erase(places_epoch_);
    } else {
        places_then_[places_epoch_] = std::move(places_now_);
    }
    places_epoch_ = text_->epoch();
    const auto then = places_then_.find(places_epoch_);
    if (then != places_then_.end()) {
        places_->restore(then->second);
    } else {
        places_->clear();
    }
    note_places();
}

std::vector<DiffPlace> EditorPage::open_places() const {
    return places_hold() ? places_->now(text()) : std::vector<DiffPlace>{};
}

std::size_t EditorPage::undecided() const {
    return places_hold() ? places_->undecided(text()) : 0;
}

void EditorPage::decide_all() {
    places_->clear();
    chosen_.clear();
    note_places();
}

bool EditorPage::editable() const {
    return !loading() && !locked() && own_view_typing(view_.get()).editable();
}

// Gives the edit that puts back what was there.
TextEdit EditorPage::change_text(const TextEdit& edit) {
    const int begin = static_cast<int>(edit.begin);
    const int end = static_cast<int>(edit.end);
    TextEdit back;
    back.begin = edit.begin;
    back.text = text_->piece(begin, end);
    const int before = text_->characters();
    {
        const OneStep step(*text_);
        text_->replace(begin, end, edit.text);
    }
    back.end = static_cast<std::size_t>(end + text_->characters() - before); // of the new text
    return back;
}

bool EditorPage::choose(const Choice& choice) {
    if (choice.edits != edits_ || !editable()) {
        return false;
    }
    if (!can_take_back()) {
        chosen_.clear();
    }
    Chosen step;
    const bool hold = places_hold();
    if (hold) {
        step.places = places_->state();
        if (choice.place) {
            places_->decide(text(), *choice.place);
        }
    }
    if (choice.edit) {
        const MergePlaces::State before = places_->state();
        step.back = change_text(*choice.edit);
        if (hold) {
            places_->follow(before, *choice.edit, choice.their_end);
        }
    }
    step.edits = edits_;
    if (chosen_.size() == kMostTakenBack) {
        chosen_.erase(chosen_.begin());
    }
    chosen_.push_back(std::move(step));
    note_places();
    return true;
}

bool EditorPage::can_take_back() const {
    return !chosen_.empty() && chosen_.back().edits == edits_ && editable();
}

bool EditorPage::take_back() {
    if (!can_take_back()) {
        return false;
    }
    const Chosen step = std::move(chosen_.back());
    chosen_.pop_back();
    if (step.back) {
        change_text(*step.back);
    }
    // A save or a load since then has made the file's version another one.
    if (step.places.theirs != nullptr && step.places.theirs == merge_base()) {
        places_->restore(step.places);
        note_places();
    }
    if (!chosen_.empty()) {
        chosen_.back().edits = edits_; // the text is as that choice left it
    }
    return true;
}

} // namespace vermilion::ui
