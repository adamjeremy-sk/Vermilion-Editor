// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The edits that the editor makes for a key or a menu item. Each is one step of Undo.

#pragma once

#include "flow/text_words.h"
#include "text/edited_text.h"

namespace vermilion {

// What an indentation is: a tab, or as many spaces as a tab is wide.
struct IndentUnit {
    int tab_width = 8;
    bool spaces = false;
};

// The column of a place, from 0, with the tabs before it as wide as they are shown.
int visual_column(const EditedText& text, int at, int tab_width);

// Every line of the selection, or the cursor's, one indentation further in or out. A line without
// text stays as it is on the way in. The selection stays on the same text.
void indent_lines(EditedText& text, const IndentUnit& unit);
void unindent_lines(EditedText& text, const IndentUnit& unit);
// Puts a tab, or spaces up to the next place of one, in the place of the selection.
void insert_indent(EditedText& text, const IndentUnit& unit);

// Starts a new line, in the place of what is selected, with the spaces and tabs that the line
// begins with, as far as they stand before the cursor. Nothing behind the cursor is taken away.
void break_line_with_indent(EditedText& text);

// Ctrl+Backspace at the start of a line, or with only blanks before the cursor in it: takes away
// the line break, or the blanks; nothing when the text is not `editable`. False, with nothing done,
// anywhere else and with a selection.
bool delete_back_to_line_start(EditedText& text, bool editable);

// The lines of the selection, or the cursor's, change places with the line below or above; they
// are selected afterwards.
bool move_lines(EditedText& text, bool down); // false: there is no place to go
// The word at the cursor, or the selection, changes places with the word behind it or the one
// before.
void move_word(TextWords& words, bool forward);

// Adds `step` to the whole number that is selected or stands at the cursor, however long it is. A
// minus right before it is its sign, but not one behind a letter, a digit or a closing bracket.
void change_number(TextWords& words, int step);

} // namespace vermilion
