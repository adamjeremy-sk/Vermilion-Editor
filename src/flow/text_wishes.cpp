// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// TextWishes: a list of who waits, each with a time limit of its own, and the count of the answers.

#include "flow/text_wishes.h"

#include <algorithm>
#include <iterator>

namespace vermilion {

void TextWishes::ask(Done done) {
    waiting_.push_back(Wish{std::move(done), std::make_unique<GlibTimer>()});
    limit(std::prev(waiting_.end()));
    begin();
}

void TextWishes::begin() {
    ++open_;
    read_();
}

// Whoever is told may ask again at once, so a wish leaves the list before.
void TextWishes::limit(std::list<Wish>::iterator wish) {
    wish->timer->start(limit_ms_, [this, wish] {
        const Wish late = std::move(*wish);
        waiting_.erase(wish);
        late.done(ClipboardText{std::nullopt, ClipboardMiss::Silent});
    });
}

void TextWishes::heard() {
    for (auto wish = waiting_.begin(); wish != waiting_.end(); ++wish) {
        limit(wish);
    }
}

void TextWishes::unwanted() {
    open_ -= std::min<std::size_t>(open_, 1);
    old_ = std::min(old_, open_);
}

void TextWishes::grant(const ClipboardText& got) {
    const Done done = std::move(waiting_.front().done);
    waiting_.pop_front();
    done(got);
}

void TextWishes::answered(unsigned owner, const ClipboardText& got) {
    open_ -= std::min<std::size_t>(open_, 1);
    if (owner != owner_) { // begun before the clipboard changed hands
        old_ -= std::min<std::size_t>(old_, 1);
        return;
    }
    if (waiting_.empty()) {
        old_ = std::min(old_, open_);
        return;
    }
    if (exact_ || old_ == 0) {
        grant(got);
        return;
    }
    const std::string text = got.text.value_or(std::string());
    const std::size_t times =
        ++seen_[{got.text ? text.size() + 1 : 0, std::hash<std::string>{}(text)}];
    if (times <= old_) {
        begin();
        return;
    }
    // Every other text that came was an old owner's, and that many fewer are still to come.
    std::size_t others = 0;
    for (const auto& [what, count] : seen_) {
        others += count;
    }
    old_ -= std::min(old_, others - times);
    old_ = std::min(old_, open_);
    grant(got);
}

void TextWishes::owner_changed(bool none) {
    ++owner_;
    old_ = open_;
    seen_.clear();
    std::list<Wish> gone;
    gone.swap(waiting_);
    for (const Wish& wish : gone) {
        wish.done(
            ClipboardText{std::nullopt, none ? ClipboardMiss::Broken : ClipboardMiss::Changed});
    }
}

} // namespace vermilion
