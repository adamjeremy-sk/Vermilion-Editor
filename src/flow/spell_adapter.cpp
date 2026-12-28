// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// SpellAdapter's switches, and what edits, the highlighting and the checker change.

#include "flow/spell_adapter.h"

#include <algorithm>
#include <utility>

namespace vermilion {

SpellAdapter::SpellAdapter(std::shared_ptr<EditedText> text, std::unique_ptr<SpellView> view,
                           SpellChecker& checker, std::function<bool()> busy)
    : text_(std::move(text)), view_(std::move(view)), checker_(checker), busy_(std::move(busy)),
      misspelt_(text_->characters()), checked_(text_->characters()) {
    view_->underline(&misspelt_);
    changes_ =
        text_->listen([this](int at, int removed, int added) { changing(at, removed, added); });
    view_->listen([this] { reset(); }, [this](int first, int last) { lines_reread(first, last); });
    listener_ = checker_.listen([this](const std::string& word) { on_checker(word); });
    if (checking()) {
        start();
    }
}

SpellAdapter::~SpellAdapter() {
    checker_.forget(listener_);
    view_->listen(nullptr, nullptr);
    view_->underline(nullptr);
}

// An edit further up has made something else of these lines: a comment, or none any more.
void SpellAdapter::lines_reread(int first, int last) {
    if (!on_) {
        return;
    }
    const PlaceRange lines{text_->line_start(first), text_->line_start(last)};
    if (piece_.has_value() && lines.from <= piece_->range.to && lines.to >= piece_->range.from) {
        piece_->touched = true;
    }
    uncheck(lines);
    schedule(0);
}

bool SpellAdapter::checking() const {
    return own_choice_.has_value() ? *own_choice_ : checker_.options().check;
}

void SpellAdapter::set_checking(bool on) {
    own_choice_ = on;
    if (on && !on_) {
        start();
    } else if (!on && on_) {
        stop();
    }
}

void SpellAdapter::set_language(const std::string& tag) {
    if (tag == own_language_) {
        return;
    }
    own_language_ = tag;
    reset();
}

std::string SpellAdapter::language() const {
    return checker_.language_for(own_language_);
}

void SpellAdapter::start() {
    on_ = true;
    reset();
}

// Everything goes: the marks, the checked text, a piece on its way and the waiting steps.
void SpellAdapter::stop() {
    on_ = false;
    ++generation_;
    piece_.reset();
    edit_pause_.stop();
    step_timer_.stop();
    dirty_.reset();
    settled_ = false;
    misspelt_.clear();
    checked_.clear();
    view_->draw();
}

// Every piece is checked again; the marks stay until their piece's new result replaces them, so
// nothing flickers.
void SpellAdapter::reset() {
    if (!on_) {
        return;
    }
    ++generation_;
    settled_ = false;
    checked_.clear();
    schedule(0);
}

void SpellAdapter::on_checker(const std::string& word) {
    if (!word.empty()) {
        forget_word(word);
        return;
    }
    if (checking() && !on_) {
        start();
    } else if (!checking() && on_) {
        stop();
    } else {
        reset();
    }
}

// Before each change. The ranges follow it even while the checking is off: they know the length of
// the text.
void SpellAdapter::changing(int at, int removed, int added) {
    misspelt_.changing(at, removed, added);
    checked_.changing(at, removed, added);
    if (!on_) {
        return;
    }
    settled_ = false;
    if (piece_.has_value() && !piece_->touched) {
        PlaceRange& range = piece_->range;
        if (at <= range.to && at + removed >= range.from) {
            piece_->touched = true;
        } else if (at < range.from) {
            range.from += added - removed;
            range.to += added - removed;
        }
    }
    if (dirty_.has_value()) {
        dirty_->from = std::min(dirty_->from, at);
        dirty_->to = std::max(at, dirty_->to - removed) + added;
    } else {
        dirty_ = PlaceRange{at, at + added};
    }
    edit_pause_.start(kEditPauseMs, [this] { after_pause(); });
}

// The pause after edits: the lines they touched are checked again.
void SpellAdapter::after_pause() {
    if (dirty_.has_value()) {
        const PlaceRange touched = *dirty_;
        dirty_.reset();
        uncheck({text_->line_start(text_->line_of(touched.from)),
                 text_->line_start(text_->line_of(touched.to) + 1)});
    }
    schedule(0);
}

void SpellAdapter::uncheck(PlaceRange range) {
    checked_.remove(range.from, range.to);
    settled_ = false;
}

bool SpellAdapter::settled() const {
    return on_ && settled_ && !piece_.has_value() && !dirty_.has_value() && !edit_pause_.pending();
}

} // namespace vermilion
