// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Each key is an edit of flow/code_edit.h or one of the text's own, with the cursor in view after.

#include <algorithm>
#include <cstring>
#include <string>

#include "flow/word_moves.h"
#include "ui/own_view_input.h"
#include "ui/pango_words.h"
#include "ui/view_typing.h"

namespace vermilion::ui {

namespace {

bool only_modifies(guint key) {
    return (key >= GDK_KEY_Shift_L && key <= GDK_KEY_Hyper_R) || key == GDK_KEY_Num_Lock ||
           key == GDK_KEY_Mode_switch || (key >= 0xFE00 && key < GDK_KEY_ISO_Left_Tab);
}

} // namespace

void ViewTyping::break_line(bool plain) {
    if (plain || !auto_indent_ || !text_.selection().empty()) {
        text_.type("\n");
    } else {
        break_line_with_indent(text_);
    }
}

void ViewTyping::tab(bool back) {
    const TextSelection selected = text_.selection();
    const int first = text_.line_of(selected.start());
    const int last = text_.line_of(selected.end());
    const bool whole = !selected.empty() &&
                       (first != last ||
                        (text_.starts_line(selected.start()) && selected.end() == line_end(last)));
    if (back) {
        unindent_lines(text_, unit());
    } else if (whole) {
        indent_lines(text_, unit());
    } else {
        insert_indent(text_, unit());
    }
}

bool ViewTyping::rub_selected() {
    const TextSelection selected = text_.selection();
    if (!selected.empty()) {
        text_.rub_out(selected.start(), selected.end());
    }
    return !selected.empty();
}

void ViewTyping::rub_back() {
    if (rub_selected()) {
        return;
    }
    const int cursor = text_.selection().cursor;
    int from = cursor;
    own_view_words(view_).backward_cursor(&from);
    if (from == cursor) {
        return;
    }
    // The letters before these tell Pango which script it is.
    constexpr int kBefore = 32;
    const int start = std::max(text_.line_start(text_.line_of(from)), from - kBefore);
    const std::string before = text_.piece(start, from);
    const std::string letter = text_.piece(from, cursor);
    if (letter != "\n" && pango_backspace_parts_letter(before + letter, before.size())) {
        char* parts = g_utf8_normalize(letter.c_str(), -1, G_NORMALIZE_NFD);
        const std::string rest =
            parts != nullptr
                ? std::string(parts, g_utf8_find_prev_char(parts, parts + strlen(parts)))
                : std::string();
        g_free(parts);
        if (!rest.empty()) {
            text_.replace(from, cursor, rest);
            return;
        }
    }
    text_.rub_out(from, cursor);
}

void ViewTyping::rub_on() {
    if (!rub_selected()) {
        const int cursor = text_.selection().cursor;
        int to = cursor;
        own_view_words(view_).forward_cursor(&to);
        text_.rub_out(cursor, to);
    }
}

void ViewTyping::rub_words(int count) {
    if (count < 0 && delete_back_to_line_start(text_, true)) {
        return;
    }
    const int cursor = text_.selection().cursor;
    const int other = place_after_words(own_view_words(view_), cursor, count);
    text_.replace(std::min(cursor, other), std::max(cursor, other), {});
}

// Up to the line's end or start, or over it from there.
void ViewTyping::rub_line(bool on) {
    if (rub_selected()) {
        return;
    }
    const int cursor = text_.selection().cursor;
    const int line = text_.line_of(cursor);
    const int edge = on ? line_end(line) : text_.line_start(line);
    const int other = edge != cursor ? edge
                      : on           ? std::min(cursor + 1, text_.characters())
                                     : std::max(cursor - 1, 0);
    text_.replace(std::min(cursor, other), std::max(cursor, other), {});
}

bool ViewTyping::rub_key(guint key, bool shift, bool control) {
    const bool on = key == GDK_KEY_Delete;
    if (!on && key != GDK_KEY_BackSpace) {
        return false;
    }
    if (on && shift && !control) {
        return false; // Cut
    }
    if (control) {
        shift ? rub_line(on) : rub_words(on ? 1 : -1);
    } else {
        on ? rub_on() : rub_back();
    }
    return true;
}

bool ViewTyping::open_completion() {
    if (completion_) {
        completion_();
    }
    return completion_ != nullptr;
}

bool ViewTyping::to_other_bracket() {
    const int other = bracket_ ? bracket_(text_.selection().cursor) : -1;
    if (other >= 0) {
        end_unfinished();
        text_.select({other, other});
        show_cursor();
    }
    return bracket_ != nullptr;
}

bool ViewTyping::alt_key(guint key) {
    switch (key) {
    case GDK_KEY_Up:
    case GDK_KEY_Down:
        move_lines(text_, key == GDK_KEY_Down);
        return true;
    case GDK_KEY_Left:
    case GDK_KEY_Right:
        move_word(own_view_words(view_), key == GDK_KEY_Right);
        return true;
    default:
        return false;
    }
}

// Without the number pad's names, and in the letters of a Latin keyboard with Ctrl.
bool ViewTyping::key(guint key, GdkModifierType held) {
    if (only_modifies(key)) {
        return false; // it may belong to what is unfinished
    }
    const bool shift = (held & GDK_SHIFT_MASK) != 0;
    const bool control = (held & GDK_CONTROL_MASK) != 0;
    const bool alt = (held & GDK_ALT_MASK) != 0;
    if (!editable_ || (held & (GDK_SUPER_MASK | GDK_META_MASK)) != 0) {
        return false;
    }
    const auto edits = [&]() -> bool {
        if (alt) {
            return !shift && !control && alt_key(key);
        }
        switch (key) {
        case GDK_KEY_Return:
        case GDK_KEY_ISO_Enter:
            if (control) {
                return false;
            }
            break_line(shift);
            return true;
        case GDK_KEY_Tab:
        case GDK_KEY_ISO_Left_Tab:
            if (control) {
                return false;
            }
            tab(shift);
            return true;
        case GDK_KEY_z:
        case GDK_KEY_y:
            if (!control || (key == GDK_KEY_y && shift)) {
                return false;
            }
            key == GDK_KEY_z && !shift ? text_.undo() : text_.redo();
            return true;
        case GDK_KEY_x:
            if (!control || !shift) {
                return false;
            }
            change_number(own_view_words(view_), -1);
            return true;
        case GDK_KEY_Insert:
            if (shift || control) {
                return false;
            }
            set_overwrite(!overwrite_);
            return true;
        default:
            return rub_key(key, shift, control);
        }
    };
    end_unfinished();
    const Own own(*this);
    if (!edits()) {
        return false;
    }
    show_cursor();
    return true;
}

} // namespace vermilion::ui
