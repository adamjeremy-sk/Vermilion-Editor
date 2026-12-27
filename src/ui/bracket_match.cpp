// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Counts brackets from the one at the cursor on, and shades the two that belong together.

#include "ui/bracket_match.h"

#include <string_view>

#include "ui/editor_scheme.h"
#include "ui/text_colours.h"

namespace vermilion::ui {

namespace {

constexpr std::string_view kPairs = "(){}[]<>";

// The bracket that belongs to `c`, and where it is: forward (1) or backward (-1); 0 for any other
// character.
gunichar pair_of(gunichar c, int* direction) {
    const std::size_t at = c < 0x80 ? kPairs.find(static_cast<char>(c)) : std::string_view::npos;
    *direction = at == std::string_view::npos ? 0 : (at % 2 == 0 ? 1 : -1);
    return *direction == 0 ? 0 : static_cast<gunichar>(kPairs[at ^ 1U]);
}

int place_kind(TextColours& colours, const GtkTextIter& at) {
    return colours.classes_at(at) & (kClassComment | kClassString);
}

bool find_from(GtkTextBuffer* buffer, const GtkTextIter& bracket, GtkTextIter* other) {
    int direction = 0;
    const gunichar own = gtk_text_iter_get_char(&bracket);
    const gunichar wanted = pair_of(own, &direction);
    if (direction == 0) {
        return false;
    }
    TextColours& colours = TextColours::of(buffer);
    const int kind = place_kind(colours, bracket);
    GtkTextIter at = bracket;
    int open = 0;
    for (int count = 0; count < kBracketReach; ++count) {
        gtk_text_iter_forward_chars(&at, direction);
        const int here = place_kind(colours, at);
        if ((here & kind) != kind) {
            return false; // out of the comment or the string that the bracket stands in
        }
        const gunichar c = here == kind ? gtk_text_iter_get_char(&at) : 0;
        if (c == wanted && open-- == 0) {
            *other = at;
            return true;
        }
        if (c == own) {
            ++open;
        }
        if (gtk_text_iter_is_end(&at) != FALSE || gtk_text_iter_is_start(&at) != FALSE) {
            return false;
        }
    }
    return false;
}

} // namespace

bool find_bracket_pair(GtkTextBuffer* buffer, const GtkTextIter& at, GtkTextIter* bracket,
                       GtkTextIter* other) {
    *bracket = at;
    if (find_from(buffer, *bracket, other)) {
        return true;
    }
    return gtk_text_iter_starts_line(bracket) == FALSE &&
           gtk_text_iter_backward_cursor_position(bracket) != FALSE &&
           find_from(buffer, *bracket, other);
}

BracketShade::BracketShade(GtkTextBuffer* buffer) : buffer_(buffer) {
    moved_ = gtkx::connect<void(GObject*, GParamSpec*)>(buffer_, "notify::cursor-position",
                                                        [this](GObject*, GParamSpec*) { rest(); });
    changed_ =
        gtkx::connect<void(GtkTextBuffer*)>(buffer_, "changed", [this](GtkTextBuffer*) { rest(); });
}

void BracketShade::set_on(bool on) {
    if (on == on_) {
        return;
    }
    on_ = on;
    timer_.stop();
    update();
}

void BracketShade::restyle() {
    take_off();
    if (on_) {
        rest();
    }
}

void BracketShade::rest() {
    if (on_) {
        timer_.start(kRestMs, [this] { update(); });
    }
}

void BracketShade::update() {
    if (!on_) {
        take_off();
        return;
    }
    GtkTextIter start;
    GtkTextIter end;
    if (tag_ != nullptr) {
        // One by one: GTK lays out again all that a tag is taken off from.
        gtk_text_buffer_get_bounds(buffer_, &start, &end);
        while (gtk_text_iter_starts_tag(&start, tag_) != FALSE ||
               gtk_text_iter_forward_to_tag_toggle(&start, tag_) != FALSE) {
            end = start;
            gtk_text_iter_forward_to_tag_toggle(&end, tag_);
            gtk_text_buffer_remove_tag(buffer_, tag_, &start, &end);
            start = end;
        }
    }
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(buffer_, &at, gtk_text_buffer_get_insert(buffer_));
    GtkTextIter bracket;
    GtkTextIter other;
    if (find_bracket_pair(buffer_, at, &bracket, &other)) {
        shade(bracket);
        shade(other);
    }
}

// Its removal from the table takes it off the text.
void BracketShade::take_off() {
    if (tag_ != nullptr) {
        gtk_text_tag_table_remove(gtk_text_buffer_get_tag_table(buffer_), tag_);
        tag_ = nullptr;
    }
}

void BracketShade::shade(const GtkTextIter& at) {
    if (tag_ == nullptr) {
        tag_ = gtk_text_buffer_create_tag(buffer_, nullptr, nullptr);
        const StyleScheme* scheme = TextColours::of(buffer_).scheme();
        const TextStyle* style = scheme != nullptr ? scheme->find("bracket-match") : nullptr;
        if (style != nullptr) {
            set_tag_style(tag_, *style);
        }
    }
    GtkTextIter end = at;
    gtk_text_iter_forward_char(&end);
    gtk_text_buffer_apply_tag(buffer_, tag_, &at, &end);
}

} // namespace vermilion::ui
