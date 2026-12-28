// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tells a key from the mouse, and has the row centred after each move of the cursor.

#include "ui/typewriter_scroll.h"

#include "ui/own_view.h"
#include "ui/row_scroll.h"

namespace vermilion::ui {

namespace {

constexpr int kButtons = GDK_BUTTON1_MASK | GDK_BUTTON2_MASK | GDK_BUTTON3_MASK;

} // namespace

// The raw events are read at the scrolled window, whose scroll bar is no part of the view, and on
// their way down to it: before every gesture of the view, whoever added it, which may move the
// cursor (the right-click menu does) or claim the press for itself.
TypewriterScroll::TypewriterScroll(GtkWidget* view, OwnText& text)
    : view_(view), moved_(text.listen_selection([this] { cursor_moved(); })),
      edited_(text.listen_after([this, &text] {
          if (text.cause() != OwnText::Cause::Load) {
              cursor_moved(); // it may be at the same place in another row
          }
      })) {
    GtkEventController* raw = gtk_event_controller_legacy_new();
    gtk_event_controller_set_propagation_phase(raw, GTK_PHASE_CAPTURE);
    raw_events_ = gtkx::connect<gboolean(GtkEventControllerLegacy*, GdkEvent*)>(
        raw, "event", [this](GtkEventControllerLegacy*, GdkEvent* event) -> gboolean {
            switch (gdk_event_get_event_type(event)) {
            case GDK_BUTTON_PRESS:
                if (gdk_button_event_get_button(event) == GDK_BUTTON_SECONDARY) {
                    menu_opened();
                    break;
                }
                pointer_pressed();
                break;
            case GDK_TOUCH_BEGIN:
                pointer_pressed();
                break;
            case GDK_MOTION_NOTIFY:
                pointer_moved((gdk_event_get_modifier_state(event) & kButtons) != 0);
                break;
            case GDK_BUTTON_RELEASE:
            case GDK_TOUCH_END:
            case GDK_TOUCH_CANCEL:
                pointer_released();
                break;
            case GDK_KEY_PRESS:
                key_pressed();
                break;
            default:
                break;
            }
            return FALSE;
        });
    gtk_widget_add_controller(gtk_widget_get_parent(view_), raw); // takes it over
}

bool TypewriterScroll::holds() const {
    return on_ && own_view_scroll(view_).centred();
}

void TypewriterScroll::let_go() {
    own_view_scroll(view_).end_centred();
}

void TypewriterScroll::set(bool on, bool on_click) {
    on_click_ = on_click;
    if (on == on_) {
        return;
    }
    on_ = on;
    RowScroll& scroll = own_view_scroll(view_);
    scroll.set_space_below(on);
    on ? scroll.centre_cursor() : scroll.end_centred();
}

void TypewriterScroll::pointer_pressed() {
    pressed_ = true;
    moved_by_press_ = false;
    let_go();
}

// The menu takes the button's release for itself. The cursor moves, if it does, while this event is
// handled, so the press is over once the main loop goes on.
void TypewriterScroll::menu_opened() {
    pointer_pressed();
    g_idle_add_full(
        G_PRIORITY_HIGH_IDLE,
        [](gpointer ticket) -> gboolean {
            TypewriterScroll* self = gtkx::AsyncGuard<TypewriterScroll>::take(ticket);
            if (self != nullptr) {
                self->pressed_ = false;
            }
            return G_SOURCE_REMOVE;
        },
        guard_.ticket(), nullptr);
}

void TypewriterScroll::pointer_released() {
    if (!pressed_) {
        return;
    }
    pressed_ = false;
    if (moved_by_press_ && on_click_ && on_) {
        own_view_scroll(view_).centre_cursor();
    }
}

void TypewriterScroll::cursor_moved() {
    if (pressed_) {
        moved_by_press_ = true;
    } else if (on_) {
        own_view_scroll(view_).centre_cursor();
    }
}

} // namespace vermilion::ui
