// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The keys that go about in a view of our own text: they scroll, move the cursor and select.

#include <algorithm>

#include "flow/word_moves.h"
#include "ui/own_view.h"
#include "ui/own_view_input.h"
#include "ui/row_scroll.h"
#include "ui/view_clipboard.h"
#include "ui/view_cursor.h"
#include "ui/view_typing.h"

namespace vermilion::ui {

namespace {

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
    case GDK_KEY_KP_Delete:
        return GDK_KEY_Delete;
    case GDK_KEY_KP_Enter:
        return GDK_KEY_Return;
    case GDK_KEY_KP_Tab:
        return GDK_KEY_Tab;
    default:
        return gdk_keyval_to_lower(key);
    }
}

// Where no cursor is to be seen, keys without Shift move the view, as in GTK's text.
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

// By words, the way the eye sees it: in a line that runs from right to left the arrows change
// places.
int beside_word(GtkWidget* view, int cursor, bool right) {
    EditedText& text = own_view_words(view).text();
    const bool turned = own_view_layout(view).line(text.line_of(cursor))->right_to_left();
    return place_after_words(own_view_words(view), cursor, right != turned ? 1 : -1);
}

// The start of the line before, or the end of the next one.
int beside_line(const EditedText& text, int cursor, bool down) {
    const int line = text.line_of(cursor);
    if (!down) {
        return text.line_start(std::max(0, line - 1));
    }
    const int last = text.line_of(text.characters());
    return line + 1 < last ? text.line_start(line + 2) - 1 : text.characters();
}

// From the cursor, or with Shift from where the last click was up to there. What was unfinished has
// ended already (ViewTyping::key()); Shift and Ctrl alone, which come here too, end nothing: they
// belong to the next letter.
bool move_by_key(GtkWidget* view, guint key, bool control, bool extend) {
    CursorMoves& moves = own_view_moves(view);
    RowScroll& scroll = own_view_scroll(view);
    const EditedText& text = own_view_words(view).text();
    const TextSelection selected = text.selection();
    const int cursor = selected.cursor;
    switch (key) {
    case GDK_KEY_Left:
    case GDK_KEY_Right:
        control ? moves.to(beside_word(view, cursor, key == GDK_KEY_Right), extend)
                : moves.sideways(key == GDK_KEY_Left ? -1 : 1, extend);
        break;
    case GDK_KEY_Up:
    case GDK_KEY_Down:
        if (control) {
            const bool down = key == GDK_KEY_Down;
            const int from = extend ? cursor : down ? selected.end() : selected.start();
            moves.to(beside_line(text, from, down), extend);
        } else {
            moves.by_rows(key == GDK_KEY_Up ? -1 : 1, extend);
        }
        break;
    case GDK_KEY_Page_Up:
    case GDK_KEY_Page_Down: {
        if (control) {
            return false; // from one tab to the next
        }
        const int page = std::max(1, scroll.whole_rows() - 1); // a row of the last stays in view
        const int rows = key == GDK_KEY_Page_Up ? -page : page;
        // The view goes as far as the cursor, which so stays at its height.
        scroll.put_at_top(own_view_layout(view).moved(scroll.top(), rows));
        moves.by_rows(rows, extend);
        break;
    }
    case GDK_KEY_Home:
        control ? moves.to(0, extend) : moves.to_row_start(extend);
        break;
    case GDK_KEY_End:
        control ? moves.to(text.characters(), extend) : moves.to_row_end(extend);
        break;
    default:
        return false;
    }
    scroll.bring_into_view(text.selection().cursor);
    own_view_cursor(view).rest();
    if (extend) {
        own_view_tell_primary(view);
    }
    return true;
}

} // namespace

guint own_view_latin_key(GtkWidget* view, guint key, guint code) {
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

bool own_view_key(GtkWidget* view, guint key, GdkModifierType held) {
    key = without_pad(key);
    if (own_view_typing(view).key(key, held)) {
        return true;
    }
    const bool shift = (held & GDK_SHIFT_MASK) != 0;
    const bool control = (held & GDK_CONTROL_MASK) != 0;
    const bool cursor = own_view_cursor(view).on();
    if ((held & GDK_ALT_MASK) != 0 && shift && !control && cursor) {
        return scroll_by_key(view, key, key == GDK_KEY_Home || key == GDK_KEY_End);
    }
    if ((held & (GDK_ALT_MASK | GDK_SUPER_MASK | GDK_META_MASK)) != 0) {
        return false;
    }
    if (control && !shift && (key == GDK_KEY_c || key == GDK_KEY_Insert)) {
        own_view_clipboard(view).copy();
        return true;
    }
    if (cursor &&
        ((control && !shift && key == GDK_KEY_x) || (shift && !control && key == GDK_KEY_Delete))) {
        own_view_clipboard(view).cut();
        return true;
    }
    if (cursor &&
        ((control && !shift && key == GDK_KEY_v) || (shift && !control && key == GDK_KEY_Insert))) {
        own_view_clipboard(view).paste();
        return true;
    }
    // The percent sign is had with Shift on many keyboards.
    if (cursor && control && key == GDK_KEY_percent) {
        return own_view_typing(view).to_other_bracket();
    }
    if (cursor && control && !shift && key == GDK_KEY_space) {
        return own_view_typing(view).open_completion();
    }
    if (cursor && control && !shift && (key == GDK_KEY_period || key == GDK_KEY_semicolon)) {
        own_view_choose_emoji(view);
        return true;
    }
    if (control && (key == GDK_KEY_a || key == GDK_KEY_slash || key == GDK_KEY_backslash)) {
        // With Shift, or the backslash, nothing is selected any more.
        if (shift || key == GDK_KEY_backslash) {
            EditedText& text = own_view_words(view).text();
            const int place = text.selection().cursor;
            text.select({place, place});
        } else {
            own_view_select_all(view);
        }
        return true;
    }
    if (key == GDK_KEY_Menu || (shift && key == GDK_KEY_F10)) {
        own_view_open_menu(view);
        return true;
    }
    return shift || cursor ? move_by_key(view, key, control, shift)
                           : scroll_by_key(view, key, control);
}

} // namespace vermilion::ui
