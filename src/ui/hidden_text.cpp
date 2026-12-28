// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Finds the text that a tag hides.

#include "ui/hidden_text.h"

#include <algorithm>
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

std::vector<GtkTextTag*> tags_that_hide(GtkTextBuffer* buffer) {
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
    return hiding;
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

void HiddenText::forget() {
    asked_ = false;
    to_ = from_;
}

// Only the tags that hide are looked for: the borders of all others, or of none, can be as far away
// as the ends of the text.
bool HiddenText::at(int place) {
    if (!asked_) {
        hiding_ = tags_that_hide(buffer_);
        asked_ = true;
    }
    if (hiding_.empty()) {
        return false;
    }
    if (place < from_ || place >= to_) {
        const GtkTextIter here = at_offset(buffer_, place);
        hidden_ = is_hidden(here);
        from_ = 0;
        to_ = gtk_text_buffer_get_char_count(buffer_) + 1;
        for (GtkTextTag* tag : hiding_) {
            GtkTextIter border = here;
            if (gtk_text_iter_toggles_tag(&border, tag) != FALSE ||
                gtk_text_iter_backward_to_tag_toggle(&border, tag) != FALSE) {
                from_ = std::max(from_, gtk_text_iter_get_offset(&border));
            }
            border = here;
            if (gtk_text_iter_forward_to_tag_toggle(&border, tag) != FALSE) {
                to_ = std::min(to_, gtk_text_iter_get_offset(&border));
            }
        }
    }
    return hidden_;
}

std::vector<TextMatch> hidden_ranges(GtkTextBuffer* buffer) {
    const std::vector<GtkTextTag*> hiding = tags_that_hide(buffer);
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
