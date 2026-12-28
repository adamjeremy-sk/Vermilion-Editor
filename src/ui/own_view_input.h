// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The mouse and the keys in a view of our own text.

#pragma once

#include <gtk/gtk.h>

#include "flow/text_words.h"
#include "text/own_text.h"

namespace vermilion::ui {

// Once, for a new view; the second when the view is disposed of, while the text is there.
void add_own_view_input(GtkWidget* view, OwnText& text);
void drop_own_view_input(GtkWidget* view);

// The commands of the clipboard, of Undo and "selection.select-all", by the names that GTK's texts
// have for them, and the menu with them: for the view's class.
void install_own_view_actions(GtkWidgetClass* view);

// Does one of them whatever the menu last said of it: for the window's own menu.
void own_view_run(GtkWidget* view, const char* action);

// When the view is allocated: its menu, if it is open, stays where it points.
void place_own_view_menu(GtkWidget* view);

// What a key does, for the tests as well; false for one that the view has nothing for. In a view
// with a cursor they move it, else they scroll; ViewTyping (ui/view_typing.h) has those that change
// the text.
bool own_view_key(GtkWidget* view, guint key, GdkModifierType held);
// What Ctrl goes with in a layout of other letters (Russian, Greek): what the key is in one with
// Latin ones, as for GTK's own shortcuts.
guint own_view_latin_key(GtkWidget* view, guint key, guint code);
// Gets every key before the view does; null for none.
void own_view_ask_first(GtkWidget* view, GtkIMContext* input_method);

// The words of the text, as its keys and double clicks go by them.
TextWords& own_view_words(GtkWidget* view);
void own_view_select_all(GtkWidget* view);
// What is selected goes to the desktop, for the middle button of the mouse.
void own_view_tell_primary(GtkWidget* view);
void own_view_open_menu(GtkWidget* view); // at the cursor
// Whether the mouse was pressed, once, on what is selected: moved from there it drags that.
bool own_view_may_drag(GtkWidget* view);
// Adds to the view's menu; null for nothing.
void own_view_set_more_menu(GtkWidget* view, GMenuModel* more);
void own_view_choose_emoji(GtkWidget* view);

} // namespace vermilion::ui
