// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Selecting, copying and going about in a text that is read.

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
    GtkWidget* menu = nullptr; // the last one, open or closed: a child of the view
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

// The keys of the number pad are the others' equals.
guint without_pad(guint key) {
    switch (key) {
    case GDK_KEY_KP_Left:
        return GDK_KEY_Left;
    case GDK_KEY_KP_Right:
        return GDK_KEY_Right;
    case GDK_KEY_KP_Up:
        return GDK_KEY_Up;
    case GDK_KEY_KP_Down:
        return GDK_KEY_Down;
    case GDK_KEY_KP_Home:
        return GDK_KEY_Home;
    case GDK_KEY_KP_End:
        return GDK_KEY_End;
    case GDK_KEY_KP_Page_Up:
        return GDK_KEY_Page_Up;
    case GDK_KEY_KP_Page_Down:
        return GDK_KEY_Page_Down;
    case GDK_KEY_KP_Insert:
        return GDK_KEY_Insert;
    default:
        return gdk_keyval_to_lower(key);
    }
}

// There is no cursor to be seen, so keys without Shift move the view, as in GTK's text.
bool scroll_by_key(GtkWidget* view, guint key, bool control) {
    RowScroll& scroll = own_view_scroll(view);
    TextLayout& layout = own_view_layout(view);
    const auto rows = [&](int count) { scroll.put_at_top(layout.moved(scroll.top(), count)); };
    GtkAdjustment* across = scroll.adjustment(GTK_ORIENTATION_HORIZONTAL);
    const auto sideways = [across](double to) { gtk_adjustment_set_value(across, to); };
    const int page = std::max(1, scroll.whole_rows() - 1); // a row of the last page stays in view
    switch (key) {
    case GDK_KEY_Up:
        rows(-1);
        return true;
    case GDK_KEY_Down:
        rows(1);
        return true;
    case GDK_KEY_Page_Up:
        rows(-page);
        return true;
    case GDK_KEY_Page_Down:
        rows(page);
        return true;
    case GDK_KEY_Left:
        sideways(gtk_adjustment_get_value(across) - gtk_adjustment_get_step_increment(across));
        return true;
    case GDK_KEY_Right:
        sideways(gtk_adjustment_get_value(across) + gtk_adjustment_get_step_increment(across));
        return true;
    case GDK_KEY_Home:
        control ? scroll.put_at_top({0, 0}) : sideways(0);
        return true;
    case GDK_KEY_End:
        control ? scroll.put_at_top(layout.at(layout.rows()))
                : sideways(gtk_adjustment_get_upper(across));
        return true;
    default:
        return false;
    }
}

// With Shift they select from where the last click was.
bool select_by_key(Input& input, guint key, bool control) {
    CursorMoves& moves = own_view_moves(input.view);
    switch (key) {
    case GDK_KEY_Left:
    case GDK_KEY_Right:
        if (control) {
            int at = input.text.selection().cursor;
            key == GDK_KEY_Right ? forward_word_end(input.words, &at)
                                 : backward_word_start(input.words, &at);
            moves.to(at, true);
        } else {
            moves.sideways(key == GDK_KEY_Left ? -1 : 1, true);
        }
        break;
    case GDK_KEY_Up:
    case GDK_KEY_Down:
        moves.by_rows(key == GDK_KEY_Up ? -1 : 1, true);
        break;
    case GDK_KEY_Page_Up:
    case GDK_KEY_Page_Down: {
        const int rows = std::max(1, own_view_scroll(input.view).whole_rows() - 1);
        moves.by_rows(key == GDK_KEY_Page_Up ? -rows : rows, true);
        break;
    }
    case GDK_KEY_Home:
        control ? moves.to(0, true) : moves.to_row_start(true);
        break;
    case GDK_KEY_End:
        control ? moves.to(input.text.characters(), true) : moves.to_row_end(true);
        break;
    default:
        return false;
    }
    own_view_scroll(input.view).bring_into_view(input.text.selection().cursor);
    tell_primary(input);
    return true;
}

// What Ctrl goes with in a layout of other letters (Russian, Greek): what the key is in one with
// Latin ones, as for GTK's own shortcuts.
guint latin_key(GtkWidget* view, guint key, guint code) {
    if (key < 0x80 || key >= 0xFE00) { // Latin already, or no letter
        return key;
    }
    GdkKeymapKey* places = nullptr;
    guint* keys = nullptr;
    int count = 0;
    if (gdk_display_map_keycode(gtk_widget_get_display(view), code, &places, &keys, &count) !=
        FALSE) {
        for (int i = 0; i < count; ++i) {
            if (places[i].level == 0 && keys[i] > 0x20 && keys[i] < 0x80) {
                key = keys[i];
                break;
            }
        }
        g_free(places);
        g_free(keys);
    }
    return key;
}

gboolean key_pressed(GtkEventControllerKey*, guint key, guint code, GdkModifierType held,
                     gpointer data) {
    auto* view = GTK_WIDGET(data);
    if ((held & GDK_CONTROL_MASK) != 0) {
        key = latin_key(view, key, code);
    }
    return own_view_key(view, key, held) ? TRUE : FALSE;
}

} // namespace

bool own_view_key(GtkWidget* view, guint key, GdkModifierType held) {
    Input& input = input_of(view);
    if ((held & (GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK)) != 0) {
        return false;
    }
    const bool shift = (held & GDK_SHIFT_MASK) != 0;
    const bool control = (held & GDK_CONTROL_MASK) != 0;
    key = without_pad(key);
    if (control && !shift && (key == GDK_KEY_c || key == GDK_KEY_Insert)) {
        copy(input);
        return true;
    }
    if (control && (key == GDK_KEY_a || key == GDK_KEY_slash || key == GDK_KEY_backslash)) {
        // With Shift, or the backslash, nothing is selected any more.
        if (shift || key == GDK_KEY_backslash) {
            const int cursor = input.text.selection().cursor;
            input.text.select({cursor, cursor});
        } else {
            select_all(input);
        }
        return true;
    }
    if (key == GDK_KEY_Menu || (shift && key == GDK_KEY_F10)) {
        open_menu_at_cursor(view);
        return true;
    }
    return shift ? select_by_key(input, key, control) : scroll_by_key(view, key, control);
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

void place_own_view_menu(GtkWidget* view) {
    if (GtkWidget* menu = input_of(view).menu) {
        gtk_popover_present(GTK_POPOVER(menu));
    }
}

void drop_own_view_input(GtkWidget* view) {
    g_object_set_data(G_OBJECT(view), kInput, nullptr);
}

} // namespace vermilion::ui
