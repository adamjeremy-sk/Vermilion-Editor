// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// CodeView's keys, and a colour that is dropped on the text.

#include "ui/code_view_keys.h"

#include <array>
#include <cstdio>
#include <utility>

#include "ui/bracket_match.h"
#include "ui/code_edit.h"
#include "ui/code_view.h"
#include "ui/gtkx/string.h"
#include "ui/view_rows.h"
#include "ui/word_moves.h"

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
    gtk_text_view_scroll_mark_onscreen(view,
                                       gtk_text_buffer_get_insert(gtk_text_view_get_buffer(view)));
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

    explicit CodeViewKeys(CodeView& of)
        : code(of), view(of.view_), buffer(gtk_text_view_get_buffer(of.view_)) {}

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
        break_line_with_indent(buffer);
        show_cursor_of(view);
        return true;
    }

    bool tab(guint key, GdkModifierType held) {
        if ((key != GDK_KEY_Tab && key != GDK_KEY_KP_Tab && key != GDK_KEY_ISO_Left_Tab) ||
            (held != 0 && held != GDK_SHIFT_MASK) || gtk_text_view_get_accepts_tab(view) == FALSE) {
            return false;
        }
        if (held == GDK_SHIFT_MASK) {
            unindent_lines(buffer, unit());
            show_cursor_of(view);
        } else if (several_lines_or_a_whole_one(buffer)) {
            indent_lines(buffer, unit());
            show_cursor_of(view);
        } else {
            insert_indent(buffer, unit());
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
            delete_back_to_line_start(buffer, editable)) {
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
        const CodeView& code = CodeView::of(widget);
        if (code.editable()) {
            move_word(gtk_text_view_get_buffer(code.view_), g_variant_get_int32(step));
            show_cursor_of(code.view_);
        }
        return TRUE;
    }

    static gboolean on_change_number(GtkWidget* widget, GVariant* step, gpointer /*data*/) {
        const CodeView& code = CodeView::of(widget);
        if (code.editable()) {
            change_number(gtk_text_view_get_buffer(code.view_), g_variant_get_int32(step));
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

void move_by_words(GtkTextView* view, int count, bool extend_selection) {
    gtk_text_view_reset_im_context(view);
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
    GtkTextIter at = cursor_of(buffer);
    if (line_runs_left(at)) {
        count = -count;
    }
    if (count < 0 && !backward_word_starts(&at, -count)) {
        gtk_text_iter_set_line_offset(&at, 0);
    } else if (count > 0 && !forward_word_ends(&at, count)) {
        gtk_text_iter_forward_to_line_end(&at);
    }
    if (extend_selection) {
        gtk_text_buffer_move_mark(buffer, gtk_text_buffer_get_insert(buffer), &at);
    } else {
        gtk_text_buffer_place_cursor(buffer, &at);
    }
    show_cursor_of(view);
}

void delete_words(GtkTextView* view, int count) {
    gtk_text_view_reset_im_context(view);
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
    GtkTextIter start = cursor_of(buffer);
    GtkTextIter end = start;
    if (count > 0 && !forward_word_ends(&end, count)) {
        gtk_text_iter_forward_to_line_end(&end);
    } else if (count <= 0 && !backward_word_starts(&start, -count)) {
        gtk_text_iter_set_line_offset(&start, 0);
    }
    gtk_text_buffer_delete_interactive(buffer, &start, &end, gtk_text_view_get_editable(view));
}

bool CodeView::editable() const {
    return gtk_text_view_get_editable(view_) != FALSE;
}

void CodeView::show_cursor() {
    show_cursor_of(view_);
}

void CodeView::move_lines(bool down) {
    if (editable()) {
        ui::move_lines(gtk_text_view_get_buffer(view_), down);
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

// A colour from another program goes in as it is written in a style sheet.
void CodeView::add_colour_drop() {
    GtkDropTarget* target = gtk_drop_target_new(GDK_TYPE_RGBA, GDK_ACTION_COPY);
    gtk_drop_target_set_preload(target, TRUE);
    using Drop = gboolean (*)(GtkDropTarget*, const GValue*, double, double, gpointer);
    const Drop drop = [](GtkDropTarget*, const GValue* value, double x, double y,
                         gpointer data) -> gboolean {
        auto* view = static_cast<GtkTextView*>(data);
        const auto* colour = static_cast<const GdkRGBA*>(g_value_get_boxed(value));
        if (colour == nullptr || gtk_text_view_get_editable(view) == FALSE) {
            return FALSE;
        }
        std::string text;
        if (colour->alpha == 1.0F) {
            const auto part = [](float share) { return static_cast<int>(share * 255.0F + 0.5F); };
            std::array<char, 8> hex{};
            std::snprintf(hex.data(), hex.size(), "#%02X%02X%02X", part(colour->red),
                          part(colour->green), part(colour->blue));
            text = hex.data();
        } else {
            text = gtkx::take_string(gdk_rgba_to_string(colour));
        }
        int left = 0;
        int top = 0;
        gtk_text_view_window_to_buffer_coords(view, GTK_TEXT_WINDOW_WIDGET, static_cast<int>(x),
                                              static_cast<int>(y), &left, &top);
        GtkTextIter at;
        gtk_text_view_get_iter_at_location(view, &at, left, top);
        GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
        gtk_text_buffer_insert(buffer, &at, text.c_str(), static_cast<int>(text.size()));
        gtk_text_buffer_place_cursor(buffer, &at);
        return TRUE;
    };
    g_signal_connect(target, "drop", G_CALLBACK(drop), view_);
    gtk_widget_add_controller(GTK_WIDGET(view_), GTK_EVENT_CONTROLLER(target));
}

} // namespace vermilion::ui
