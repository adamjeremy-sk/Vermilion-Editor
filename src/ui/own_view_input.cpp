// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The mouse, the menu, and what is copied; the keys are in own_view_keys.cpp.

#include "ui/own_view_input.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>

#include "core/translate.h"
#include "flow/text_words.h"
#include "flow/word_moves.h"
#include "gtkx/object_ptr.h"
#include "ui/own_view.h"
#include "ui/pango_words.h"
#include "ui/row_scroll.h"
#include "ui/view_cursor.h"
#include "ui/view_typing.h"

namespace vermilion::ui {

namespace {

constexpr char kInput[] = "vermilion-own-view-input";
constexpr guint kRowTime = 50; // milliseconds a row, while the mouse is held outside the view

struct Input {
    Input(GtkWidget* widget, OwnText& own)
        : view(widget), text(own), words(own, pango_word_breaks, [this](int at) {
              return own_view_layout(view).hidden(text.line_of(at));
          }) {}
    ~Input() {
        stop();
        close_menu();
    }

    void stop() {
        if (timer != 0) {
            g_source_remove(timer);
            timer = 0;
        }
    }

    void close_menu() {
        if (menu != nullptr) {
            gtk_widget_unparent(std::exchange(menu, nullptr));
        }
    }

    GtkWidget* view;
    OwnText& text;
    TextWords words;
    GtkEventControllerKey* keys = nullptr; // the view's
    GtkWidget* menu = nullptr;             // the last one, open or closed: a child of the view
    // What the press selected: a place, a word or a line. It stays selected while the mouse moves.
    PlaceRange pressed;
    int presses = 1;
    double x = 0; // of the mouse
    double y = 0;
    guint timer = 0;
};

Input& input_of(gpointer view) {
    return *static_cast<Input*>(g_object_get_data(G_OBJECT(view), kInput));
}

// What a click takes at the mouse: once a place, twice a word, three times a line.
PlaceRange taken(Input& input) {
    const int place = own_view_place_at(input.view, input.x, input.y);
    if (input.presses == 2) {
        return word_around(input.words, place);
    }
    if (input.presses >= 3) {
        const int line = own_view_row_at(input.view, input.y).line;
        return {input.text.line_start(line), input.text.line_start(line + 1)};
    }
    return {place, place};
}

// What is selected, without the lines that are folded away: nobody sees that those are selected.
std::string selected_text(Input& input) {
    const TextSelection selection = input.text.selection();
    TextLayout& layout = own_view_layout(input.view);
    const int last = input.text.line_of(selection.end());
    std::string out;
    int from = selection.start();
    for (int line = input.text.line_of(from); line <= last; ++line) {
        if (layout.hidden(line)) {
            out += input.text.piece(from, std::max(from, input.text.line_start(line)));
            from = std::min(input.text.line_start(line + 1), selection.end());
        }
    }
    return out + input.text.piece(from, selection.end());
}

void tell_primary(Input& input) {
    if (!input.text.selection().empty()) { // what is selected elsewhere stays there otherwise
        gdk_clipboard_set_text(gtk_widget_get_primary_clipboard(input.view),
                               selected_text(input).c_str());
    }
}

void extend(Input& input) {
    const PlaceRange here = taken(input);
    const bool back = here.from < input.pressed.from;
    input.text.select({back ? input.pressed.to : input.pressed.from,
                       back ? here.from : std::max(here.to, input.pressed.to)});
}

// How far the mouse is outside of a stretch: below 0 before it, above 0 behind.
double outside(double at, double from, double to) {
    return at < from ? at - from : at >= to ? at - to + 1 : 0;
}

// The further away the mouse is, the faster: so many steps.
int steps_for(double away, double step) {
    return away == 0 ? 0 : std::clamp(static_cast<int>(away / step), -9, 9) + (away < 0 ? -1 : 1);
}

double outside_across(const Input& input) {
    return own_view_layout(input.view).room().wrap
               ? 0
               : outside(input.x, own_view_scroll(input.view).beside(),
                         gtk_widget_get_width(input.view));
}

double outside_down(const Input& input) {
    return outside(input.y, 0, gtk_widget_get_height(input.view));
}

gboolean scroll_on(gpointer view) {
    Input& input = input_of(view);
    const double height = own_view_row_height(input.view);
    const int rows = steps_for(outside_down(input), height);
    const int across = steps_for(outside_across(input), height);
    if (rows == 0 && across == 0) {
        input.timer = 0;
        return G_SOURCE_REMOVE;
    }
    RowScroll& scroll = own_view_scroll(input.view);
    if (rows != 0) {
        scroll.put_at_top(own_view_layout(input.view).moved(scroll.top(), rows));
    }
    scroll.scroll_across(across * height);
    extend(input);
    return G_SOURCE_CONTINUE;
}

void pressed(GtkGestureClick* click, int presses, double x, double y, gpointer view) {
    Input& input = input_of(view);
    own_view_typing(input.view).end_unfinished();
    own_view_cursor(input.view).rest();
    if (x < own_view_scroll(input.view).beside()) {
        // The gutter had nothing for it: nothing is selected then, as after any click.
        input.pressed = {-1, -1};
        const int start = input.text.line_start(own_view_row_at(input.view, y).line);
        input.text.select({start, start});
        return;
    }
    gtk_widget_grab_focus(input.view);
    input.presses = (presses - 1) % 3 + 1;
    input.x = x;
    input.y = y;
    const GdkModifierType held =
        gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(click));
    if ((held & GDK_SHIFT_MASK) != 0 && presses == 1) {
        const int anchor = input.text.selection().anchor;
        input.pressed = {anchor, anchor};
        extend(input);
        return;
    }
    input.pressed = taken(input);
    own_view_moves(input.view).to(input.pressed.from, false); // rows begin at its x again
    input.text.select({input.pressed.from, input.pressed.to});
}

void dragged(GtkGestureDrag* drag, double x, double y, gpointer view) {
    Input& input = input_of(view);
    if (input.pressed.from < 0) {
        return;
    }
    double from_x = 0;
    double from_y = 0;
    gtk_gesture_drag_get_start_point(drag, &from_x, &from_y);
    if (gtk_drag_check_threshold(input.view, static_cast<int>(from_x), static_cast<int>(from_y),
                                 static_cast<int>(from_x + x),
                                 static_cast<int>(from_y + y)) == FALSE &&
        input.text.selection() == TextSelection{input.pressed.from, input.pressed.to}) {
        return; // the hand shook in a click
    }
    input.x = from_x + x;
    input.y = from_y + y;
    extend(input);
    if (input.timer == 0 && (outside_down(input) != 0 || outside_across(input) != 0)) {
        input.timer = g_timeout_add(kRowTime, scroll_on, view);
    }
}

void drag_ended(GtkGestureDrag*, double, double, gpointer view) {
    Input& input = input_of(view);
    input.stop();
    tell_primary(input);
}

void copy(Input& input) {
    if (!input.text.selection().empty()) {
        gdk_clipboard_set_text(gtk_widget_get_clipboard(input.view), selected_text(input).c_str());
    }
}

void select_all(Input& input) {
    input.text.select({0, input.text.characters()});
    tell_primary(input);
}

// At a point of the view, or at the cursor for the keyboard.
void open_menu(GtkWidget* view, const GdkRectangle& at) {
    const auto menu = gtkx::ObjectPtr<GMenu>::adopt(g_menu_new());
    g_menu_append(menu.get(), tr("_Copy"), "clipboard.copy");
    g_menu_append(menu.get(), tr("Select _All"), "selection.select-all");
    Input& input = input_of(view);
    input.close_menu();
    const bool some = !input.text.selection().empty();
    gtk_widget_action_set_enabled(view, "clipboard.copy", some ? TRUE : FALSE);
    GtkWidget* popover = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu.get()));
    gtk_widget_set_parent(popover, view);
    gtk_popover_set_has_arrow(GTK_POPOVER(popover), FALSE);
    gtk_popover_set_pointing_to(GTK_POPOVER(popover), &at);
    gtk_widget_set_halign(popover, GTK_ALIGN_START);
    input.menu = popover;
    gtk_popover_popup(GTK_POPOVER(popover));
}

void menu_pressed(GtkGestureClick*, int, double x, double y, gpointer view) {
    Input& input = input_of(view);
    if (x < own_view_scroll(input.view).beside()) {
        return;
    }
    gtk_widget_grab_focus(input.view);
    open_menu(input.view, {static_cast<int>(x), static_cast<int>(y), 1, 1});
}

// Menu, or Shift+F10.
void open_menu_at_cursor(GtkWidget* view) {
    Input& input = input_of(view);
    const int cursor = input.text.selection().cursor;
    RowScroll& scroll = own_view_scroll(view);
    TextLayout& layout = own_view_layout(view);
    const TextLayout::Row row = layout.row_of(cursor);
    const TextLayout::Row top = scroll.top();
    const auto down = static_cast<double>(layout.rows_above(row.line) + row.row -
                                          layout.rows_above(top.line) - top.row + 1);
    const double y = std::clamp(down * own_view_row_height(view), 0.0,
                                static_cast<double>(gtk_widget_get_height(view)));
    const double x = std::clamp(scroll.left() + layout.x_of(cursor), 0.0,
                                static_cast<double>(gtk_widget_get_width(view)));
    open_menu(view, {static_cast<int>(x), static_cast<int>(y), 1, 1});
}

gboolean key_pressed(GtkEventControllerKey*, guint key, guint code, GdkModifierType held,
                     gpointer data) {
    auto* view = GTK_WIDGET(data);
    if ((held & GDK_CONTROL_MASK) != 0) {
        key = own_view_latin_key(view, key, code);
    }
    return own_view_key(view, key, held) ? TRUE : FALSE;
}

} // namespace

TextWords& own_view_words(GtkWidget* view) {
    return input_of(view).words;
}

void own_view_copy(GtkWidget* view) {
    copy(input_of(view));
}

void own_view_select_all(GtkWidget* view) {
    select_all(input_of(view));
}

void own_view_tell_primary(GtkWidget* view) {
    tell_primary(input_of(view));
}

void own_view_open_menu(GtkWidget* view) {
    open_menu_at_cursor(view);
}

void add_own_view_input(GtkWidget* view, OwnText& text) {
    g_object_set_data_full(G_OBJECT(view), kInput, new Input(view, text),
                           [](gpointer input) { delete static_cast<Input*>(input); });
    GtkGesture* click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
    g_signal_connect(click, "pressed", G_CALLBACK(pressed), view);
    gtk_widget_add_controller(view, GTK_EVENT_CONTROLLER(click));
    GtkGesture* menu = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(menu), GDK_BUTTON_SECONDARY);
    g_signal_connect(menu, "pressed", G_CALLBACK(menu_pressed), view);
    gtk_widget_add_controller(view, GTK_EVENT_CONTROLLER(menu));
    GtkGesture* drag = gtk_gesture_drag_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(drag), GDK_BUTTON_PRIMARY);
    g_signal_connect(drag, "drag-update", G_CALLBACK(dragged), view);
    g_signal_connect(drag, "drag-end", G_CALLBACK(drag_ended), view);
    gtk_widget_add_controller(view, GTK_EVENT_CONTROLLER(drag));
    gtk_gesture_group(click, drag);
    GtkEventController* keys = gtk_event_controller_key_new();
    g_signal_connect(keys, "key-pressed", G_CALLBACK(key_pressed), view);
    gtk_widget_add_controller(view, keys);
    input_of(view).keys = GTK_EVENT_CONTROLLER_KEY(keys);
    gtk_widget_set_cursor_from_name(view, "text");
}

void install_own_view_actions(GtkWidgetClass* view) {
    gtk_widget_class_install_action(
        view, "clipboard.copy", nullptr,
        [](GtkWidget* self, const char*, GVariant*) { copy(input_of(self)); });
    gtk_widget_class_install_action(
        view, "selection.select-all", nullptr,
        [](GtkWidget* self, const char*, GVariant*) { select_all(input_of(self)); });
}

void own_view_ask_first(GtkWidget* view, GtkIMContext* input_method) {
    gtk_event_controller_key_set_im_context(input_of(view).keys, input_method);
}

void place_own_view_menu(GtkWidget* view) {
    if (GtkWidget* menu = input_of(view).menu) {
        gtk_popover_present(GTK_POPOVER(menu));
    }
}

void drop_own_view_input(GtkWidget* view) {
    g_object_set_data(G_OBJECT(view), kInput, nullptr);
}

} // namespace vermilion::ui
