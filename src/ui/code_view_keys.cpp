// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// CodeView's keys.

#include "ui/code_view_keys.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <utility>

#include "flow/code_edit.h"
#include "flow/word_moves.h"
#include "gtkx/string.h"
#include "ui/bracket_match.h"
#include "ui/code_view.h"
#include "ui/cursor_arrival.h"
#include "ui/view_rows.h"

namespace vermilion::ui {

namespace {

constexpr auto kAltShift = static_cast<GdkModifierType>(GDK_ALT_MASK | GDK_SHIFT_MASK);
constexpr auto kCtrlShift = static_cast<GdkModifierType>(GDK_CONTROL_MASK | GDK_SHIFT_MASK);

GtkTextIter cursor_of(GtkTextBuffer* buffer) {
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(buffer, &at, gtk_text_buffer_get_insert(buffer));
    return at;
}

void show_cursor_of(GtkTextView* view) {
    bring_into_view(view, cursor_of(gtk_text_view_get_buffer(view)), {});
}

// Whether the first letter that has a direction runs from right to left.
bool line_runs_left(const GtkTextIter& at) {
    GtkTextIter place = at;
    gtk_text_iter_set_line_offset(&place, 0);
    for (; gtk_text_iter_ends_line(&place) == FALSE; gtk_text_iter_forward_char(&place)) {
        const gunichar c = gtk_text_iter_get_char(&place);
        if (g_unichar_isalpha(c) != FALSE) {
            return runs_to_the_left(c);
        }
    }
    return false;
}

std::string text_of_key(guint key) {
    std::array<char, 6> letter{};
    const int size = g_unichar_to_utf8(gdk_keyval_to_unicode(key), letter.data());
    const std::string text(letter.data(), static_cast<std::size_t>(size));
    return text[0] == '\0' ? std::string() : text;
}

bool several_lines_or_a_whole_one(GtkTextBuffer* buffer) {
    GtkTextIter start;
    GtkTextIter end;
    if (gtk_text_buffer_get_selection_bounds(buffer, &start, &end) == FALSE) {
        return false;
    }
    return gtk_text_iter_get_line(&start) != gtk_text_iter_get_line(&end) ||
           (gtk_text_iter_starts_line(&start) != FALSE && gtk_text_iter_ends_line(&end) != FALSE);
}

} // namespace

// Each of them answers whether the key was for it.
struct CodeViewKeys {
    CodeView& code;
    GtkTextView* view;
    GtkTextBuffer* buffer;
    EditedText& text;

    explicit CodeViewKeys(CodeView& of)
        : code(of), view(of.view_), buffer(gtk_text_view_get_buffer(of.view_)), text(*of.text_) {}

    IndentUnit unit() const { return {code.tab_width_, code.types_spaces_}; }

    // An input method comes first: a key may be part of a character that is not whole yet.
    // `handled` when it took the key and put in what the key says; `done` when it took it
    // otherwise.
    void ask_input_method(GtkEventControllerKey* controller, guint key, bool* handled, bool* done) {
        GdkEvent* event =
            gtk_event_controller_get_current_event(GTK_EVENT_CONTROLLER(controller)); // borrowed
        code.committed_.clear();
        if (event != nullptr && gtk_text_view_im_context_filter_keypress(view, event) != FALSE) {
            *handled = true;
            *done = code.committed_ != text_of_key(key);
        }
        code.committed_.clear();
    }

    bool break_line(guint key, GdkModifierType state) {
        constexpr int kOther = GDK_SHIFT_MASK | GDK_CONTROL_MASK | GDK_SUPER_MASK;
        if (!code.auto_indent_ || (key != GDK_KEY_Return && key != GDK_KEY_KP_Enter) ||
            (state & kOther) != 0 || gtk_text_buffer_get_has_selection(buffer) != FALSE) {
            return false;
        }
        break_line_with_indent(text);
        show_cursor_of(view);
        return true;
    }

    bool tab(guint key, GdkModifierType held) {
        if ((key != GDK_KEY_Tab && key != GDK_KEY_KP_Tab && key != GDK_KEY_ISO_Left_Tab) ||
            (held != 0 && held != GDK_SHIFT_MASK) || gtk_text_view_get_accepts_tab(view) == FALSE) {
            return false;
        }
        if (held == GDK_SHIFT_MASK) {
            unindent_lines(text, unit());
            show_cursor_of(view);
        } else if (several_lines_or_a_whole_one(buffer)) {
            indent_lines(text, unit());
            show_cursor_of(view);
        } else {
            insert_indent(text, unit());
        }
        return true;
    }

    gboolean pressed(GtkEventControllerKey* controller, guint key, GdkModifierType state) {
        const bool editable = code.editable();
        bool handled = false;
        if (editable) {
            bool done = false;
            ask_input_method(controller, key, &handled, &done);
            if (done) {
                return GDK_EVENT_STOP;
            }
        }
        const auto held =
            static_cast<GdkModifierType>(state & gtk_accelerator_get_default_mod_mask());
        if (editable && (break_line(key, state) || tab(key, held))) {
            return GDK_EVENT_STOP;
        }
        if (key == GDK_KEY_BackSpace && held == GDK_CONTROL_MASK &&
            delete_back_to_line_start(text, editable)) {
            return GDK_EVENT_STOP;
        }
        return handled ? GDK_EVENT_STOP : GDK_EVENT_PROPAGATE;
    }

    static gboolean open_completion(GtkWidget* widget, GVariant* /*nothing*/, gpointer /*data*/) {
        const std::function<void()>& open = CodeView::of(widget).open_completion_;
        if (open) {
            open();
        }
        return TRUE;
    }

    static gboolean on_move_lines(GtkWidget* widget, GVariant* down, gpointer /*data*/) {
        CodeView::of(widget).move_lines(g_variant_get_boolean(down) != FALSE);
        return TRUE;
    }

    static gboolean on_move_word(GtkWidget* widget, GVariant* step, gpointer /*data*/) {
        CodeView& code = CodeView::of(widget);
        if (code.editable()) {
            move_word(code.words(), g_variant_get_int32(step) > 0);
            show_cursor_of(code.view_);
        }
        return TRUE;
    }

    static gboolean on_change_number(GtkWidget* widget, GVariant* step, gpointer /*data*/) {
        CodeView& code = CodeView::of(widget);
        if (code.editable()) {
            change_number(code.words(), g_variant_get_int32(step));
        }
        return TRUE;
    }

    static gboolean on_other_bracket(GtkWidget* widget, GVariant* /*nothing*/, gpointer /*data*/) {
        GtkTextView* view = GTK_TEXT_VIEW(widget);
        GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
        GtkTextIter bracket;
        GtkTextIter other;
        if (find_bracket_pair(buffer, cursor_of(buffer), &bracket, &other)) {
            gtk_text_buffer_place_cursor(buffer, &other);
            show_cursor_of(view);
        }
        return TRUE;
    }
};

void add_code_view_bindings(GtkWidgetClass* klass) {
    gtk_widget_class_add_binding(klass, GDK_KEY_space, GDK_CONTROL_MASK,
                                 CodeViewKeys::open_completion, nullptr);
    gtk_widget_class_add_binding(klass, GDK_KEY_percent, GDK_CONTROL_MASK,
                                 CodeViewKeys::on_other_bracket, nullptr);
    gtk_widget_class_add_binding(klass, GDK_KEY_x, kCtrlShift, CodeViewKeys::on_change_number, "i",
                                 -1);
    for (const guint key : {GDK_KEY_Up, GDK_KEY_KP_Up, GDK_KEY_Down, GDK_KEY_KP_Down}) {
        const bool down = key == GDK_KEY_Down || key == GDK_KEY_KP_Down;
        gtk_widget_class_add_binding(klass, key, GDK_ALT_MASK, CodeViewKeys::on_move_lines, "b",
                                     down ? TRUE : FALSE);
    }
    for (const guint key : {GDK_KEY_Left, GDK_KEY_KP_Left, GDK_KEY_Right, GDK_KEY_KP_Right}) {
        const bool right = key == GDK_KEY_Right || key == GDK_KEY_KP_Right;
        gtk_widget_class_add_binding(klass, key, GDK_ALT_MASK, CodeViewKeys::on_move_word, "i",
                                     right ? 1 : -1);
    }
    struct Scroll {
        guint back;
        guint back_keypad;
        guint on;
        guint on_keypad;
        GtkScrollStep step;
    };
    constexpr Scroll kScrolls[] = {
        {GDK_KEY_Up, GDK_KEY_KP_Up, GDK_KEY_Down, GDK_KEY_KP_Down, GTK_SCROLL_STEPS},
        {GDK_KEY_Page_Up, GDK_KEY_KP_Page_Up, GDK_KEY_Page_Down, GDK_KEY_KP_Page_Down,
         GTK_SCROLL_PAGES},
        {GDK_KEY_Home, GDK_KEY_KP_Home, GDK_KEY_End, GDK_KEY_KP_End, GTK_SCROLL_ENDS}};
    for (const Scroll& scroll : kScrolls) {
        for (const auto& [key, count] : {std::pair{scroll.back, -1},
                                         {scroll.back_keypad, -1},
                                         {scroll.on, 1},
                                         {scroll.on_keypad, 1}}) {
            gtk_widget_class_add_binding_signal(klass, key, kAltShift, "move-viewport", "(ii)",
                                                static_cast<int>(scroll.step), count);
        }
    }
}

void CodeView::move_by_words(int count, bool extend_selection) {
    gtk_text_view_reset_im_context(view_);
    if (line_runs_left(cursor_of(gtk_text_view_get_buffer(view_)))) {
        count = -count;
    }
    const TextSelection selected = text_->selection();
    const int at = place_after_words(selected.cursor, count);
    text_->select({extend_selection ? selected.anchor : at, at});
    show_cursor();
}

void CodeView::delete_words(int count) {
    gtk_text_view_reset_im_context(view_);
    const int cursor = text_->selection().cursor;
    const int other = place_after_words(cursor, count);
    if (editable() && other != cursor) {
        text_->begin_step();
        text_->replace(std::min(cursor, other), std::max(cursor, other), {});
        text_->end_step();
    }
}

// Where there is none: the end of the line, or of the next one from there, or the line's start.
int CodeView::place_after_words(int from, int count) {
    int at = from;
    if (count > 0 && !forward_word_ends(words(), &at, count)) {
        const int last = text_->line_of(text_->characters());
        const auto end_of = [this, last](int line) {
            return line < last ? text_->line_start(line + 1) - 1 : text_->characters();
        };
        const int line = text_->line_of(at);
        return end_of(at == end_of(line) ? line + 1 : line);
    }
    if (count < 0 && !backward_word_starts(words(), &at, -count)) {
        return text_->line_start(text_->line_of(at));
    }
    return at;
}

TextWords& CodeView::words() {
    words_asked_ = true;
    return *words_;
}

bool CodeView::editable() const {
    return gtk_text_view_get_editable(view_) != FALSE;
}

void CodeView::show_cursor() {
    show_cursor_of(view_);
}

void CodeView::move_lines(bool down) {
    if (editable()) {
        vermilion::move_lines(*text_, down);
        show_cursor();
    }
}

void CodeView::add_keys() {
    GtkEventController* keys = gtk_event_controller_key_new(); // the view takes it over
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    key_pressed_ = gtkx::connect<gboolean(GtkEventControllerKey*, guint, guint, GdkModifierType)>(
        keys, "key-pressed",
        [this](GtkEventControllerKey* controller, guint key, guint, GdkModifierType state) {
            return CodeViewKeys(*this).pressed(controller, key, state);
        });
    key_released_ = gtkx::connect<void(GtkEventControllerKey*, guint, guint, GdkModifierType)>(
        keys, "key-released",
        [this](GtkEventControllerKey* controller, guint, guint, GdkModifierType) {
            GdkEvent* event = gtk_event_controller_get_current_event(
                GTK_EVENT_CONTROLLER(controller)); // borrowed
            if (editable() && event != nullptr) {
                gtk_text_view_im_context_filter_keypress(view_, event);
            }
        });
    gtk_widget_add_controller(GTK_WIDGET(view_), keys);
}

} // namespace vermilion::ui
