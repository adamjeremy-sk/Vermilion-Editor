// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A text buffer written down with its cursor: "|" is the cursor, and "^" the other end of the
// selection, where there is one.

#pragma once

#include <gtk/gtk.h>

#include <algorithm>
#include <functional>
#include <string>

#include "ui/gtkx/object_ptr.h"
#include "ui/gtkx/string.h"

namespace vermilion::test {

inline void put_marked(GtkTextBuffer* buffer, std::string text) {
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
    gtk_text_buffer_set_text(buffer, text.c_str(), static_cast<int>(text.size()));
    const auto place = [&](std::size_t byte, GtkTextIter* at) {
        gtk_text_buffer_get_iter_at_offset(
            buffer, at,
            static_cast<int>(
                g_utf8_strlen(text.c_str(), static_cast<gssize>(std::min(byte, text.size())))));
    };
    GtkTextIter insert;
    GtkTextIter bound;
    place(cursor, &insert);
    place(other, &bound);
    gtk_text_buffer_select_range(buffer, &insert, &bound);
}

inline std::string marked_text(GtkTextBuffer* buffer) {
    GtkTextIter start;
    GtkTextIter end;
    GtkTextIter insert;
    GtkTextIter bound;
    gtk_text_buffer_get_bounds(buffer, &start, &end);
    gtk_text_buffer_get_iter_at_mark(buffer, &insert, gtk_text_buffer_get_insert(buffer));
    gtk_text_buffer_get_iter_at_mark(buffer, &bound, gtk_text_buffer_get_selection_bound(buffer));
    const auto piece = [](const GtkTextIter& from, const GtkTextIter& to) {
        return gtkx::take_string(gtk_text_iter_get_slice(&from, &to));
    };
    const int order = gtk_text_iter_compare(&insert, &bound);
    if (order == 0) {
        return piece(start, insert) + "|" + piece(insert, end);
    }
    return order < 0 ? piece(start, insert) + "|" + piece(insert, bound) + "^" + piece(bound, end)
                     : piece(start, bound) + "^" + piece(bound, insert) + "|" + piece(insert, end);
}

// `text` after `run`.
inline std::string after(const std::string& text, const std::function<void(GtkTextBuffer*)>& run) {
    const auto buffer = gtkx::ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr));
    put_marked(buffer.get(), text);
    run(buffer.get());
    return marked_text(buffer.get());
}

} // namespace vermilion::test
