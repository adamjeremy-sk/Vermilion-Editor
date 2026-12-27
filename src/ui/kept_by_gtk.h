// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Ways around what GTK 4.14 keeps until the program ends, or gives up too soon.

#pragma once

#include <gtk/gtk.h>

#include "gtkx/object_ptr.h"

namespace vermilion::ui {

// Empties a text whose view goes, so that whatever still holds on to it holds on to nothing large.
// It is no edit: nobody hears of it.
void release_text(GtkTextBuffer* buffer);

// Makes Copy and Cut of a class of text views put the selected text on the clipboard as plain text,
// by whichever way they are asked for: a key, a menu of ours, or the view's own menu. GTK's own
// keep a copy of the buffer for each time, some seven times as large as the text. For class_init.
void copy_plain_text(GtkTextViewClass* klass);

// Takes the page at `index` out of a notebook, with its label. GTK 4.14 forgets to give its
// reference to the label back, which then stays with all that is in it: 21 KB for each closed tab.
void remove_page(GtkNotebook* notebook, int index);

// The same for the label of a page that stays until the notebook itself goes. Once for each page.
void free_label_with(GtkNotebook* notebook, int index);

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

// While this lives, the desktop is not told what is selected in the text of a code view; at the end
// it is told once, as the selection is then. GTK tells it at every deletion and every place of the
// cursor, and on X11 asks the server for the time each time: Shift+Tab on 24,000 selected lines
// took ten seconds, and its Undo thirty. For every step of many edits; one may be inside another.
// And for every edit that selects something else at its end: a text gives the primary selection up
// when nothing is selected for a moment, and takes it again. When both fall into the same
// millisecond, GTK takes the X server's word about the first for one about the second, and drops
// what was just selected. Then it is selected once more (LB-82).
class QuietSelection {
public:
    explicit QuietSelection(GtkTextBuffer* buffer); // borrowed; it must outlive this object
    ~QuietSelection();

    QuietSelection(const QuietSelection&) = delete;
    QuietSelection& operator=(const QuietSelection&) = delete;

private:
    GtkTextBuffer* buffer_;
    GdkClipboard* primary_ = nullptr;             // borrowed; null when there is nothing to do
    gtkx::ObjectPtr<GdkContentProvider> content_; // what it held, while its word is stopped
};

} // namespace vermilion::ui
