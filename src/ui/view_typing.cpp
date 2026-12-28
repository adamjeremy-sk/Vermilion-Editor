// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Listens to the input method and puts in what it has finished.

#include "ui/view_typing.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

#include "gtkx/soon.h"
#include "ui/own_view.h"
#include "ui/own_view_input.h"
#include "ui/row_scroll.h"
#include "ui/view_cursor.h"

namespace vermilion::ui {

ViewTyping::ViewTyping(GtkWidget* view, OwnText& text)
    : view_(view), text_(text),
      input_(gtkx::ObjectPtr<GtkIMContext>::adopt(gtk_im_multicontext_new())) {
    GtkIMContext* input = input_.get();
    g_signal_connect_swapped(
        input, "commit",
        G_CALLBACK(+[](ViewTyping* self, const char* typed) { self->finished(typed); }), this);
    g_signal_connect(input, "preedit-changed", G_CALLBACK(on_unfinished), this);
    g_signal_connect(input, "retrieve-surrounding", G_CALLBACK(on_around), this);
    g_signal_connect(input, "delete-surrounding", G_CALLBACK(on_delete_around), this);
    g_signal_connect_swapped(view_, "realize", G_CALLBACK(+[](ViewTyping* self) {
                                 gtk_im_context_set_client_widget(self->input_.get(), self->view_);
                             }),
                             this);
    g_signal_connect_swapped(view_, "unrealize", G_CALLBACK(+[](ViewTyping* self) {
                                 gtk_im_context_set_client_widget(self->input_.get(), nullptr);
                             }),
                             this);
}

void ViewTyping::drop() {
    if (view_ != nullptr) {
        if (forget_ != 0) {
            g_source_remove(std::exchange(forget_, 0));
        }
        g_signal_handlers_disconnect_by_data(view_, this);
        g_signal_handlers_disconnect_by_data(input_.get(), this);
        gtk_im_context_set_client_widget(input_.get(), nullptr);
        view_ = nullptr;
    }
}

void ViewTyping::set_editable(bool on) {
    if (on != editable_) {
        end_unfinished();
        editable_ = on;
        gtk_accessible_update_property(GTK_ACCESSIBLE(view_), GTK_ACCESSIBLE_PROPERTY_READ_ONLY,
                                       on ? FALSE : TRUE, -1);
    }
}

void ViewTyping::set_overwrite(bool on) {
    if (on != overwrite_) {
        overwrite_ = on;
        own_view_cursor(view_).rest();
        if (overwrite_told_) {
            overwrite_told_();
        }
    }
}

IndentUnit ViewTyping::unit() const {
    return {own_view_tab_width(view_), spaces_};
}

// Behind its last letter.
int ViewTyping::line_end(int line) const {
    return line < text_.line_of(text_.characters()) ? text_.line_start(line + 1) - 1
                                                    : text_.characters();
}

void ViewTyping::show_cursor() {
    own_view_scroll(view_).bring_into_view(text_.selection().cursor);
    own_view_cursor(view_).rest();
}

// ibus gives the word and does not say that nothing is unfinished any more, unless something new is
// already. What it goes on showing it gives once more at every reset and whenever the view loses
// the keyboard, however often and whatever came between. So a word that was put in is not put in
// again before the input method shows something else. At a reset ibus says that it shows nothing
// any more and gives the word after that, in the same moment: the word is forgotten when that is
// over.
void ViewTyping::finished(const char* typed) {
    if (!unfinished_ && typed != nullptr && !given_.empty() && given_ == typed) {
        return;
    }
    finished_ = true;
    put_in(typed);
    if (!unfinished_) {
        return;
    }
    char* text = nullptr;
    gtk_im_context_get_preedit_string(input_.get(), &text, nullptr, nullptr);
    const bool new_ones = text != nullptr && *text != '\0' && letters_ != text;
    g_free(text);
    if (!new_ones) {
        given_ = letters_;
        own_view_show_unfinished(view_, 0, {}, nullptr);
        set_unfinished(false);
    }
}

void ViewTyping::put_in(const char* typed) {
    if (!editable_ || typed == nullptr || *typed == '\0') {
        return;
    }
    const Own own(*this);
    int over = 0;
    if (overwrite_ && text_.selection().empty() && *typed != '\n') {
        const int cursor = text_.selection().cursor;
        const int end = line_end(text_.line_of(cursor));
        int next = cursor;
        for (glong left = g_utf8_strlen(typed, -1); left > 0 && next < end; --left) {
            own_view_words(view_).forward_cursor(&next);
        }
        over = std::min(next, end) - cursor;
    }
    text_.type(typed, over);
    show_cursor();
}

void ViewTyping::on_unfinished(GtkIMContext* input, gpointer typing) {
    auto& self = *static_cast<ViewTyping*>(typing);
    char* text = nullptr;
    PangoAttrList* looks = nullptr;
    int cursor = 0;
    gtk_im_context_get_preedit_string(input, &text, &looks, &cursor);
    std::string letters = self.editable_ && text != nullptr ? text : "";
    self.letters_ = letters;
    if (!letters.empty()) {
        self.given_.clear(); // it shows something else
    } else if (self.forget_ == 0 && !self.given_.empty()) {
        self.forget_ = gtkx::run_soon(
            [](gpointer typing) {
                auto& later = *static_cast<ViewTyping*>(typing);
                later.forget_ = 0;
                later.given_.clear();
            },
            &self);
    }
    g_free(text);
    std::replace(letters.begin(), letters.end(), '\n', ' '); // it stays in its row
    const bool any = !letters.empty();
    self.unfinished_cursor_ = cursor;
    own_view_show_unfinished(self.view_, self.text_.selection().cursor, std::move(letters), looks);
    pango_attr_list_unref(looks);
    self.set_unfinished(any);
    if (any) {
        self.show_cursor();
    }
}

void ViewTyping::set_unfinished(bool on) {
    const bool ended = unfinished_ && !on;
    unfinished_ = on;
    if (ended && finished_told_) {
        finished_told_();
    }
}

// What stands around the cursor, for input methods that go by it or correct it (Korean, Thai).
gboolean ViewTyping::on_around(GtkIMContext* input, gpointer typing) {
    const auto& self = *static_cast<ViewTyping*>(typing);
    constexpr int kAround = 500; // characters on each side
    const TextSelection selection = self.text_.selection();
    const int line = self.text_.line_of(selection.cursor);
    const int from = std::max(self.text_.line_start(line), selection.cursor - kAround);
    const int to = std::min(self.line_end(line), selection.cursor + kAround);
    const std::string before = self.text_.piece(from, selection.cursor);
    const std::string around = before + self.text_.piece(selection.cursor, to);
    const int anchor = std::clamp(selection.anchor, from, to);
    gtk_im_context_set_surrounding_with_selection(
        input, around.c_str(), static_cast<int>(around.size()), static_cast<int>(before.size()),
        static_cast<int>(self.text_.piece(from, anchor).size()));
    return TRUE;
}

gboolean ViewTyping::on_delete_around(GtkIMContext* /*input*/, int offset, int count,
                                      gpointer typing) {
    auto& self = *static_cast<ViewTyping*>(typing);
    const std::int64_t from = std::int64_t{self.text_.selection().cursor} + offset;
    if (!self.editable_ || from < 0 || count < 0 || from + count > self.text_.characters()) {
        return FALSE;
    }
    const Own own(self);
    self.text_.replace(static_cast<int>(from), static_cast<int>(from) + count, {});
    return TRUE;
}

// One that drops the letters at a reset has them put in by us. GTK's own shows a dead accent or the
// digits of a character's number, which are no text.
void ViewTyping::settle() {
    if (!unfinished_) {
        return;
    }
    const char* const id = gtk_im_multicontext_get_context_id(GTK_IM_MULTICONTEXT(input_.get()));
    const bool words = g_strcmp0(id, "gtk-im-context-simple") != 0;
    const std::string letters = letters_;
    finished_ = false;
    end_unfinished();
    if (!finished_ && words) {
        put_in(letters.c_str());
    }
}

// A letter that is typed by itself is never the repetition of a word, which it can only be taken
// for when that word is the same one letter.
void ViewTyping::pressed(guint key, GdkModifierType held) {
    if ((held & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK)) != 0) {
        return;
    }
    char letter[7] = {};
    g_unichar_to_utf8(gdk_keyval_to_unicode(key), letter);
    if (given_ == letter) {
        given_.clear();
    }
}

// An input method is not reset without a reason: ibus puts what it showed last in once more then.
void ViewTyping::end_unfinished() {
    if (!unfinished_) {
        return;
    }
    const Own own(*this);
    gtk_im_context_reset(input_.get());
    if (unfinished_) { // one that has nothing to say about it
        own_view_show_unfinished(view_, 0, {}, nullptr);
        set_unfinished(false);
    }
}

void ViewTyping::text_moved() {
    if (own_ == 0 && unfinished_) {
        end_unfinished();
    }
}

void ViewTyping::cursor_at(const GdkRectangle& area) {
    if (gdk_rectangle_equal(&area, &cursor_) == FALSE) {
        cursor_ = area;
        gtk_im_context_set_cursor_location(input_.get(), &cursor_);
    }
}

} // namespace vermilion::ui
