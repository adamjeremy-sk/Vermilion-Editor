// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A text of our own as the tests use it: words put in, and a search that is shown in it.

#pragma once

#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include "core/text_matches.h"
#include "flow/search_session.h"
#include "text/own_text.h"

namespace vermilion::test {

// At the cursor, as a step of its own.
inline void type_in(OwnText& text, std::string_view words) {
    const int at = text.selection().cursor;
    text.replace(at, at, words);
}

// In the place of all there is: an edit, too.
inline void set_all(OwnText& text, std::string_view words) {
    text.replace(0, text.characters(), words);
}

// A search that shows its matches nowhere but here.
class Shown : public SearchView {
public:
    void show_matches(const std::vector<TextMatch>* matches) override {
        ++times;
        matches != nullptr ? shown = *matches : shown = {};
        any = matches != nullptr;
    }
    std::vector<TextMatch> hidden() const override { return folded; }

    std::vector<TextMatch> shown;
    std::vector<TextMatch> folded;
    bool any = false;
    int times = 0;
};

inline SearchedText searched_text(std::shared_ptr<OwnText> text) {
    if (text == nullptr) {
        return {};
    }
    return {std::move(text), std::make_shared<Shown>()};
}

} // namespace vermilion::test
