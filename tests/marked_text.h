// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A text written down with its cursor: "|" is the cursor, and "^" the other end of the
// selection, where there is one.

#pragma once

#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <functional>
#include <string>

#include "gtkx/object_ptr.h"
#include "plain_text.h"
#include "text/edited_text.h"
#include "text/own_text.h"
#include "ui/text_of_buffer.h"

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

inline void put_marked(GtkTextBuffer* buffer, const std::string& text) {
    const Marked marked = read_marks(text);
    gtk_text_buffer_set_text(buffer, marked.text.c_str(), static_cast<int>(marked.text.size()));
    ui::TextOfBuffer(buffer).select(marked.selection);
}

inline std::string marked_text(GtkTextBuffer* buffer) {
    return marked_text(ui::TextOfBuffer(buffer));
}

// `text` after `run`: in GTK's text, and the same in our own and, where it is ASCII, in the plain
// one.
inline std::string after(const std::string& text, const std::function<void(EditedText&)>& run) {
    const auto buffer = gtkx::ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
    put_marked(buffer.get(), text);
    ui::TextOfBuffer gtk(buffer.get());
    run(gtk);
    if (g_str_is_ascii(text.c_str()) != FALSE) {
        const Marked marked = read_marks(text);
        PlainText plain(marked.text);
        plain.select(marked.selection);
        run(plain);
        EXPECT_EQ(marked_text(plain), marked_text(gtk));
        EXPECT_FALSE(plain.step_open());
        EXPECT_EQ(plain.hushes, 0);
    }
    OwnText own;
    own.load(read_marks(text).text);
    own.select(read_marks(text).selection);
    run(own);
    EXPECT_EQ(marked_text(own), marked_text(gtk));
    return marked_text(gtk);
}

} // namespace vermilion::test
