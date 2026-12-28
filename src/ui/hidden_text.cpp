// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Finds the text that a tag hides.

#include "ui/hidden_text.h"

#include <iterator>
#include <memory>
#include <set>

namespace vermilion::ui {

namespace {

GtkTextIter at_offset(GtkTextBuffer* buffer, int offset) {
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_offset(buffer, &at, offset);
    return at;
}

} // namespace

// Whether the text at `at` is hidden: the tag that counts most, of those that say, decides.
bool is_hidden(const GtkTextIter& at) {
    const std::unique_ptr<GSList, decltype(&g_slist_free)> tags(gtk_text_iter_get_tags(&at),
                                                                &g_slist_free);
    gboolean hidden = FALSE;
    for (const GSList* one = tags.get(); one != nullptr; one = one->next) { // the last counts most
        gboolean says = FALSE;
        g_object_get(one->data, "invisible-set", &says, nullptr);
        if (says != FALSE) {
            g_object_get(one->data, "invisible", &hidden, nullptr);
        }
    }
    return hidden != FALSE;
}

bool HiddenText::at(int place) {
    if (place < from_ || place >= to_) {
        GtkTextIter start = at_offset(buffer_, place);
        GtkTextIter end = start;
        hidden_ = is_hidden(start);
        if (gtk_text_iter_toggles_tag(&start, nullptr) == FALSE) {
            gtk_text_iter_backward_to_tag_toggle(&start, nullptr);
        }
        gtk_text_iter_forward_to_tag_toggle(&end, nullptr);
        from_ = gtk_text_iter_get_offset(&start);
        to_ = gtk_text_iter_get_offset(&end);
    }
    return hidden_;
}

std::vector<TextMatch> hidden_ranges(GtkTextBuffer* buffer) {
    std::vector<GtkTextTag*> hiding; // borrowed
    gtk_text_tag_table_foreach(
        gtk_text_buffer_get_tag_table(buffer),
        [](GtkTextTag* tag, gpointer data) {
            gboolean says = FALSE;
            g_object_get(tag, "invisible-set", &says, nullptr);
            if (says != FALSE) {
                static_cast<std::vector<GtkTextTag*>*>(data)->push_back(tag);
            }
        },
        &hiding);
    std::set<int> borders;
    for (GtkTextTag* tag : hiding) {
        GtkTextIter at = at_offset(buffer, 0);
        do {
            borders.insert(gtk_text_iter_get_offset(&at));
        } while (gtk_text_iter_forward_to_tag_toggle(&at, tag));
    }
    std::vector<TextMatch> ranges;
    for (auto border = borders.begin(); border != borders.end(); ++border) {
        const auto next = std::next(border);
        if (is_hidden(at_offset(buffer, *border))) {
            ranges.push_back(TextMatch{
                *border, next == borders.end() ? gtk_text_buffer_get_char_count(buffer) : *next});
        }
    }
    return ranges;
}

} // namespace vermilion::ui
