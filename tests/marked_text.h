// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A text written down with its cursor: "|" is the cursor, and "^" the other end of the
// selection, where there is one.

#pragma once

#include <glib.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <string>

#include "plain_text.h"
#include "text/edited_text.h"
#include "text/own_text.h"

namespace vermilion::test {

struct Marked {
    std::string text;
    TextSelection selection; // in characters
};

inline Marked read_marks(std::string text) {
    const auto take = [&text](char mark) {
        const std::size_t at = text.find(mark);
        if (at != std::string::npos) {
            text.erase(at, 1);
        }
        return at;
    };
    std::size_t other = take('^');
    const std::size_t cursor = take('|');
    if (other == std::string::npos) {
        other = cursor;
    } else if (cursor < other) {
        --other;
    }
    const auto place = [&text](std::size_t byte) {
        return static_cast<int>(
            g_utf8_strlen(text.c_str(), static_cast<gssize>(std::min(byte, text.size()))));
    };
    return {text, {place(other), place(cursor)}};
}

inline std::string marked_text(const EditedText& text) {
    const TextSelection selected = text.selection();
    const std::string start = text.piece(0, selected.start());
    const std::string end = text.piece(selected.end(), text.characters());
    if (selected.empty()) {
        return start + "|" + end;
    }
    const bool back = selected.cursor < selected.anchor;
    return start + (back ? "|" : "^") + text.piece(selected.start(), selected.end()) +
           (back ? "^" : "|") + end;
}

inline void put_marked(OwnText& document, const std::string& text) {
    const Marked marked = read_marks(text);
    document.load(marked.text);
    document.select(marked.selection);
}

// `text` after `run`: in our own text and, where it is ASCII, the same in the plain one.
inline std::string after(const std::string& text, const std::function<void(EditedText&)>& run) {
    OwnText own;
    put_marked(own, text);
    run(own);
    if (g_str_is_ascii(text.c_str()) != FALSE) {
        const Marked marked = read_marks(text);
        PlainText plain(marked.text);
        plain.select(marked.selection);
        run(plain);
        EXPECT_EQ(marked_text(plain), marked_text(own));
        EXPECT_FALSE(plain.step_open());
        EXPECT_EQ(plain.hushes, 0);
    }
    return marked_text(own);
}

} // namespace vermilion::test
