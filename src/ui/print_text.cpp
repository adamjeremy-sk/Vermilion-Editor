// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The copy of a document for the printer, and the attributes of its lines.

#include "ui/print_text.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>

#include "gtkx/string.h"
#include "ui/editor_scheme.h"
#include "ui/text_colours.h"

namespace vermilion::ui {

namespace {

guint16 channel(float value) {
    return static_cast<guint16>(std::clamp(value, 0.0f, 1.0f) * 65535.0f);
}

// Adds `attribute` (taken over) for the bytes `begin` to `end`.
void add(PangoAttrList* list, PangoAttribute* attribute, std::size_t begin, std::size_t end) {
    attribute->start_index = static_cast<guint>(begin);
    attribute->end_index = static_cast<guint>(end);
    pango_attr_list_insert(list, attribute);
}

// To the next place where a tag begins or ends, or to `stop` when there is none before it. GTK's
// gtk_text_iter_forward_to_tag_toggle() knows no `stop`: from a line without a tag it walks to the
// next one that has some, be it at the far end of the text, and does so again for every line.
void forward_to_toggle(GtkTextIter* at, const GtkTextIter& stop) {
    while (gtk_text_iter_forward_char(at) != FALSE && gtk_text_iter_compare(at, &stop) < 0) {
        if (gtk_text_iter_toggles_tag(at, nullptr) != FALSE) {
            return;
        }
    }
    *at = stop;
}

} // namespace

PrintText::PrintText(GtkTextBuffer* document)
    : copy_(gtkx::ObjectPtr<GtkTextBuffer>::adopt(gtk_text_buffer_new(nullptr))) {
    GtkTextIter begin;
    GtkTextIter end;
    gtk_text_buffer_get_bounds(document, &begin, &end);
    const std::string text =
        gtkx::take_string(gtk_text_buffer_get_text(document, &begin, &end, TRUE));
    GtkTextBuffer* copy = copy_.get();
    gtk_text_buffer_set_enable_undo(copy, FALSE);
    gtk_text_buffer_set_text(copy, text.c_str(), static_cast<int>(text.size()));
    TextColours::of(copy).set_language(TextColours::of(document).language());
    TextColours::of(copy).set_scheme(editor_scheme(false));
    if (gtk_text_buffer_get_selection_bounds(document, &begin, &end) != FALSE) {
        selection_begin_ = gtk_text_iter_get_offset(&begin);
        selection_end_ = gtk_text_iter_get_offset(&end);
    }
}

PrintPart PrintText::all() const {
    return part(0, gtk_text_buffer_get_char_count(copy_.get()));
}

PrintPart PrintText::part(int begin, int end) const {
    GtkTextBuffer* copy = copy_.get();
    PrintPart part;
    part.begin = begin;
    part.end = end;
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_offset(copy, &at, begin);
    part.first_line = gtk_text_iter_get_line(&at);
    gtk_text_buffer_get_iter_at_offset(copy, &at, end);
    part.last_line = gtk_text_iter_get_line(&at);
    if (part.last_line > part.first_line && gtk_text_iter_starts_line(&at) != FALSE) {
        --part.last_line;
    }
    return part;
}

void PrintText::line_bounds(const PrintPart& part, std::size_t index, GtkTextIter* begin,
                            GtkTextIter* end) const {
    GtkTextBuffer* copy = copy_.get();
    gtk_text_buffer_get_iter_at_line(copy, begin, part.first_line + static_cast<int>(index));
    *end = *begin;
    if (gtk_text_iter_ends_line(end) == FALSE) {
        gtk_text_iter_forward_to_line_end(end);
    }
    if (gtk_text_iter_get_offset(begin) < part.begin) {
        gtk_text_iter_set_offset(begin, part.begin);
    }
    if (gtk_text_iter_get_offset(end) > part.end) {
        gtk_text_iter_set_offset(end, part.end);
    }
}

std::string PrintText::line(const PrintPart& part, std::size_t index) const {
    GtkTextIter begin;
    GtkTextIter end;
    line_bounds(part, index, &begin, &end);
    return gtkx::take_string(gtk_text_iter_get_text(&begin, &end));
}

std::size_t PrintText::colour_lines(const PrintPart& part, std::size_t index, std::size_t count,
                                    std::int64_t limit_us) {
    const std::size_t last = std::min(index + count, part.lines()) - 1;
    return static_cast<std::size_t>(TextColours::of(copy_.get())
                                        .finish(part.first_line + static_cast<int>(index),
                                                part.first_line + static_cast<int>(last),
                                                limit_us));
}

const PrintText::Look& PrintText::look_of(GtkTextTag* tag) {
    const auto known = looks_.find(tag);
    if (known != looks_.end()) {
        return known->second;
    }
    Look look;
    gboolean coloured = FALSE;
    gboolean weighted = FALSE;
    gboolean slanted = FALSE;
    gboolean underlined = FALSE;
    gboolean struck = FALSE;
    GdkRGBA* colour = nullptr; // a copy of ours
    int weight = 0;
    PangoUnderline underline = PANGO_UNDERLINE_NONE;
    gboolean strike = FALSE;
    g_object_get(tag, "foreground-set", &coloured, "foreground-rgba", &colour, "weight-set",
                 &weighted, "weight", &weight, "style-set", &slanted, "style", &look.style,
                 "underline-set", &underlined, "underline", &underline, "strikethrough-set",
                 &struck, "strikethrough", &strike, nullptr);
    if (coloured != FALSE && colour != nullptr) {
        look.coloured = true;
        look.colour = *colour;
    }
    if (colour != nullptr) {
        gdk_rgba_free(colour);
    }
    look.weight = weighted != FALSE ? weight : 0;
    look.style = slanted != FALSE ? look.style : PANGO_STYLE_NORMAL;
    look.underlined = underlined != FALSE && underline != PANGO_UNDERLINE_NONE;
    look.struck = struck != FALSE && strike != FALSE;
    return looks_.emplace(tag, look).first->second;
}

// The tags at `at`, the ones that count more after the others, for the bytes `begin` to `end`: a
// later attribute of a kind takes the place of an earlier one.
void PrintText::add_run(PangoAttrList* list, const GtkTextIter& at, std::size_t begin,
                        std::size_t end) {
    GSList* tags = gtk_text_iter_get_tags(&at); // the list is ours, the tags are borrowed
    for (GSList* node = tags; node != nullptr; node = node->next) {
        const Look& look = look_of(GTK_TEXT_TAG(node->data));
        if (look.coloured) {
            add(list,
                pango_attr_foreground_new(channel(look.colour.red), channel(look.colour.green),
                                          channel(look.colour.blue)),
                begin, end);
        }
        if (look.weight != 0) {
            add(list, pango_attr_weight_new(static_cast<PangoWeight>(look.weight)), begin, end);
        }
        if (look.style != PANGO_STYLE_NORMAL) {
            add(list, pango_attr_style_new(look.style), begin, end);
        }
        if (look.underlined) {
            add(list, pango_attr_underline_new(PANGO_UNDERLINE_SINGLE), begin, end);
        }
        if (look.struck) {
            add(list, pango_attr_strikethrough_new(TRUE), begin, end);
        }
    }
    g_slist_free(tags);
}

AttrListPtr PrintText::attributes(const PrintPart& part, std::size_t index, std::size_t begin,
                                  std::size_t end) {
    AttrListPtr list(pango_attr_list_new(), &pango_attr_list_unref);
    if (TextColours::of(copy_.get()).language() == nullptr) {
        return list;
    }
    GtkTextIter at;
    GtkTextIter stop;
    line_bounds(part, index, &at, &stop);
    const int base = gtk_text_iter_get_line_index(&at);
    const auto byte = [base](const GtkTextIter& place) {
        return static_cast<std::size_t>(gtk_text_iter_get_line_index(&place) - base);
    };
    gtk_text_iter_set_line_index(&at, base + static_cast<int>(begin));
    std::size_t from = begin;
    while (from < end) {
        GtkTextIter next = at;
        forward_to_toggle(&next, stop);
        const std::size_t to = std::min(byte(next), end);
        add_run(list.get(), at, from - begin, to - begin);
        at = next;
        from = to;
    }
    return list;
}

} // namespace vermilion::ui
