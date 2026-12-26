// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Ways around what GTK 4.14 and GtkSourceView 5.12 keep until the program ends, or give up too
// soon.

#pragma once

#include <gtk/gtk.h>

namespace vermilion::ui {

// Empties a text whose view goes: GtkSourceView keeps the buffer of every view that showed line
// numbers, so what it keeps is to be empty. It is no edit: nobody hears of it.
void release_text(GtkTextBuffer* buffer);

// Makes Copy and Cut of a class of text views put the selected text on the clipboard as plain text,
// by whichever way they are asked for: a key, a menu of ours, or the view's own menu. GTK's own
// keep a copy of the buffer for each time, some seven times as large as the text. For class_init.
void copy_plain_text(GtkTextViewClass* klass);

// Keeps what is selected in a text view while this object lives, and lets an entry select its own
// text meanwhile. X11 has one primary selection, and GTK's text buffer drops what is selected in it
// when another widget takes that over, as an entry does when it gets the keyboard. For the windows
// that open over a text: Find, Replace, Go to Line.
class KeepSelection {
public:
    // Both are borrowed and must outlive this object; `view` may be null. `entry` is the one that
    // gets the keyboard: now, or when the window manager gives its window the focus.
    KeepSelection(GtkTextView* view, GtkWidget* entry);
    ~KeepSelection();

    KeepSelection(const KeepSelection&) = delete;
    KeepSelection& operator=(const KeepSelection&) = delete;

private:
    GtkTextView* view_;
    GtkWidget* entry_;
    int insert_ = 0;
    int bound_ = 0;
};

} // namespace vermilion::ui
