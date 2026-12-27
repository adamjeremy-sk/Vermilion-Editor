// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// TextWishes: a list of who waits, each with a time limit of its own.

#include "flow/text_wishes.h"

#include <iterator>
#include <utility>

namespace vermilion {

// Whoever is told may ask again at once, so a wish leaves the list before.
void TextWishes::ask(Done done) {
    waiting_.push_back(Wish{std::move(done), std::make_unique<GlibTimer>()});
    const auto wish = std::prev(waiting_.end());
    wish->timer->start(limit_ms_, [this, wish] {
        const Wish late = std::move(*wish);
        waiting_.erase(wish);
        late.done(ClipboardText{std::nullopt, true});
    });
}

TextWishes::Done TextWishes::take() {
    if (waiting_.empty()) {
        return {};
    }
    Done done = std::move(waiting_.front().done);
    waiting_.pop_front();
    return done;
}

void TextWishes::owner_changed() {
    std::list<Wish> gone;
    gone.swap(waiting_);
    for (const Wish& wish : gone) {
        wish.done(ClipboardText{});
    }
}

} // namespace vermilion
