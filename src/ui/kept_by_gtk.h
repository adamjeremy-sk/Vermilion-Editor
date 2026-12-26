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

// Selects the whole text of an entry while `view` (may be null) keeps its own selection. X11 has
// one primary selection, and GTK's text buffer drops what is selected in it when another widget
// takes that over.
void select_entry(GtkWidget* entry, GtkTextView* view);

} // namespace vermilion::ui
