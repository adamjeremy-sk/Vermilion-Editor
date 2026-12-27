// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Follows what was selected while a pasted text is on its way, and puts the text in its place.

#include "ui/paste_place.h"

#include <algorithm>

#include "ui/view_place.h"

namespace vermilion::ui {

namespace {

gtkx::ObjectPtr<GtkTextMark> mark(GtkTextBuffer* buffer, const GtkTextIter& at, bool left) {
    return gtkx::ObjectPtr<GtkTextMark>::ref(
        gtk_text_buffer_create_mark(buffer, nullptr, &at, left ? TRUE : FALSE));
}

// The pastes on their way, in the order in which they were asked for.
std::vector<PastePlace*>& on_their_way() {
    static std::vector<PastePlace*> places;
    return places;
}

void remove(const gtkx::ObjectPtr<GtkTextMark>& mark) {
    if (!gtk_text_mark_get_deleted(mark.get())) {
        gtk_text_buffer_delete_mark(gtk_text_mark_get_buffer(mark.get()), mark.get());
    }
}

} // namespace

PastePlace::PastePlace(GtkTextView* view, const GtkTextIter& at)
    : editable_(gtk_text_view_get_editable(view) != FALSE) {
    g_weak_ref_init(&view_, view);
    on_their_way().push_back(this);
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
    deleted_ = gtkx::connect<void(GtkTextBuffer*, GtkTextIter*, GtkTextIter*)>(
        buffer, "delete-range", [this](GtkTextBuffer*, GtkTextIter* from, GtkTextIter* until) {
            about_to_go(*from, *until);
        });
    GtkTextIter from;
    GtkTextIter until;
    if (gtk_text_buffer_get_selection_bounds(buffer, &from, &until) == FALSE ||
        gtk_text_iter_compare(&at, &from) < 0 || gtk_text_iter_compare(&until, &at) < 0) {
        at_ = mark(buffer, at, true);
        return;
    }
    at_ = mark(buffer, from, true);
    runs_.emplace_back(mark(buffer, from, false), mark(buffer, until, true));
    inserted_ = gtkx::connect<void(GtkTextBuffer*, GtkTextIter*, char*, int)>(
        buffer, "insert-text",
        [this](GtkTextBuffer*, GtkTextIter* typed_at, char*, int) { keep_out(*typed_at); });
}

PastePlace::~PastePlace() {
    std::vector<PastePlace*>& places = on_their_way();
    places.erase(std::remove(places.begin(), places.end(), this), places.end());
    inserted_.disconnect();
    deleted_.disconnect();
    remove(at_);
    for (const Run& run : runs_) {
        remove(run.first);
        remove(run.second);
    }
    g_weak_ref_clear(&view_);
}

// Something is about to be put in at this place: a run that has it inside becomes two around it.
void PastePlace::keep_out(const GtkTextIter& typed_at) {
    GtkTextBuffer* buffer = gtk_text_iter_get_buffer(&typed_at); // borrowed
    for (std::size_t i = 0; i < runs_.size(); ++i) {
        GtkTextIter from;
        GtkTextIter until;
        gtk_text_buffer_get_iter_at_mark(buffer, &from, runs_[i].first.get());
        gtk_text_buffer_get_iter_at_mark(buffer, &until, runs_[i].second.get());
        if (gtk_text_iter_compare(&from, &typed_at) < 0 &&
            gtk_text_iter_compare(&typed_at, &until) < 0) {
            Mark end = std::exchange(runs_[i].second, mark(buffer, typed_at, true));
            runs_.emplace_back(mark(buffer, typed_at, false), std::move(end));
            return;
        }
    }
}

// Nobody but the program changes a text that cannot be edited, and the whole of it only when its
// file is read again.
void PastePlace::about_to_go(const GtkTextIter& from, const GtkTextIter& until) {
    const auto view =
        gtkx::ObjectPtr<GtkTextView>::adopt(static_cast<GtkTextView*>(g_weak_ref_get(&view_)));
    if (view && gtk_text_view_get_editable(view.get()) == FALSE &&
        gtk_text_iter_is_start(&from) != FALSE && gtk_text_iter_is_end(&until) != FALSE) {
        replaced_ = true;
    }
}

void PastePlace::push_later(const GtkTextIter& from, const GtkTextIter& until) const {
    GtkTextBuffer* buffer = gtk_text_iter_get_buffer(&from); // borrowed
    const std::vector<PastePlace*>& places = on_their_way();
    for (auto other = std::find(places.begin(), places.end(), this); other != places.end();
         ++other) {
        if (*other == this || gtk_text_mark_get_buffer((*other)->at_.get()) != buffer) {
            continue;
        }
        GtkTextIter at;
        gtk_text_buffer_get_iter_at_mark(buffer, &at, (*other)->at_.get());
        if (gtk_text_iter_equal(&at, &from) != FALSE) {
            gtk_text_buffer_move_mark(buffer, (*other)->at_.get(), &until);
        }
    }
}

bool PastePlace::put_in(const std::string& text) {
    inserted_.disconnect();
    deleted_.disconnect();
    const auto view =
        gtkx::ObjectPtr<GtkTextView>::adopt(static_cast<GtkTextView*>(g_weak_ref_get(&view_)));
    if (!view || text.empty()) {
        return true;
    }
    if (gtk_text_view_get_editable(view.get()) == FALSE) {
        return !editable_;
    }
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view.get()); // borrowed
    if (gtk_text_mark_get_buffer(at_.get()) != buffer) {
        return true;
    }
    gtk_text_buffer_begin_user_action(buffer);
    for (const Run& run : runs_) {
        GtkTextIter from;
        GtkTextIter until;
        gtk_text_buffer_get_iter_at_mark(buffer, &from, run.first.get());
        gtk_text_buffer_get_iter_at_mark(buffer, &until, run.second.get());
        // The ends of an empty run have passed each other when something was typed there.
        if (gtk_text_iter_compare(&from, &until) < 0) {
            gtk_text_buffer_delete(buffer, &from, &until);
        }
    }
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(buffer, &at,
                                     replaced_ ? gtk_text_buffer_get_insert(buffer) : at_.get());
    const int from = gtk_text_iter_get_offset(&at);
    gtk_text_buffer_insert(buffer, &at, text.data(), static_cast<int>(text.size()));
    gtk_text_buffer_end_user_action(buffer);
    GtkTextIter begin;
    gtk_text_buffer_get_iter_at_offset(buffer, &begin, from);
    push_later(begin, at);
    GtkTextIter cursor;
    gtk_text_buffer_get_iter_at_mark(buffer, &cursor, gtk_text_buffer_get_insert(buffer));
    if (gtk_text_iter_equal(&cursor, &at) != FALSE) {
        show_cursor(view.get());
    }
    return true;
}

} // namespace vermilion::ui
