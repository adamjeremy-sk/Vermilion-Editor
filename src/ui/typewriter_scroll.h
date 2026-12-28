// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Typewriter mode: the line with the cursor stays in the middle of the view while the text moves.

#pragma once

#include <gtk/gtk.h>

#include <memory>

#include "gtkx/async_guard.h"
#include "gtkx/signal.h"
#include "text/own_text.h"

namespace vermilion::ui {

// Keeps the cursor's row of a view of our own text in the middle of its height while it is on
// (Adam, 2026-12-23). The text starts at the top as in any view, so the row is centred from half a
// view down; below the last one is room, so that this one can be centred too.
//
// What moves the text is the cursor when the keyboard or a command moves it: typing, the arrow
// keys, Undo, Find Next. A press of the mouse does not, nor what is selected while the button is
// down, so the text never slides away under the pointer; with `on_click` the row is centred when
// the button is let go. A turn of the wheel or a drag of the scroll bar scrolls as always, until
// the next move of the cursor. Until then the row also stays in the middle when the view changes
// its size (RowScroll::centre_cursor). Main loop only.
class TypewriterScroll {
public:
    // Both are borrowed: this object goes before them. The view is already the child of its
    // scrolled window. It starts off, and then changes nothing.
    TypewriterScroll(GtkWidget* view, OwnText& text);

    TypewriterScroll(const TypewriterScroll&) = delete;
    TypewriterScroll& operator=(const TypewriterScroll&) = delete;

    // On: the room below the text is made and the cursor's row centred. Off: the room goes, and
    // the text stays where it is as far as it can.
    void set(bool on, bool on_click);

    // What the handler of raw events tells: a button went down or up, the right one opened the
    // menu, the pointer moved with a button down or without one, or a key was pressed. The last
    // two also end a press whose end was never told, as after a drag that dropped text. Public for
    // the tests.
    void pointer_pressed();
    void pointer_released();
    void menu_opened();
    void pointer_moved(bool button_down) { pressed_ = pressed_ && button_down; }
    void key_pressed() { pressed_ = false; }

    // Whether the row stands in the middle and stays there when the view changes: nobody has
    // scrolled away from it.
    bool holds() const;
    // Leaves the text where it is until the cursor moves again.
    void let_go();

private:
    void cursor_moved();

    GtkWidget* view_;
    bool on_ = false;
    bool on_click_ = false;
    bool pressed_ = false;        // a button of the mouse is down
    bool moved_by_press_ = false; // the cursor has moved since it went down
    std::unique_ptr<EditedText::Listener> moved_;
    std::unique_ptr<EditedText::Listener> edited_;
    gtkx::SignalConnection raw_events_;
    gtkx::AsyncGuard<TypewriterScroll> guard_{this}; // last member: it goes first
};

} // namespace vermilion::ui
