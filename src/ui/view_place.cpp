// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// ViewPlace: the position read from the view, and GTK sent back to it.

#include "ui/view_place.h"
#include "ui/code_view.h"
#include "ui/cursor_arrival.h"

#include <algorithm>

namespace vermilion::ui {

namespace {

// How often GTK is asked to go to the place: once is enough but for a drawing that comes between.
constexpr int kTries = 5;

// The iterator at a line and a character of it, both clamped to the text.
GtkTextIter iter_at(GtkTextBuffer* text, int line, int offset) {
    GtkTextIter at;
    const int last = gtk_text_buffer_get_line_count(text) - 1;
    gtk_text_buffer_get_iter_at_line(text, &at, std::clamp(line, 0, last));
    GtkTextIter end = at;
    if (!gtk_text_iter_ends_line(&end)) {
        gtk_text_iter_forward_to_line_end(&end);
    }
    gtk_text_iter_set_line_offset(&at, std::clamp(offset, 0, gtk_text_iter_get_line_offset(&end)));
    return at;
}

} // namespace

ViewPlace::ViewPlace(GtkTextView* view, GtkScrolledWindow* scrolled)
    : view_(view),
      scroll_(gtkx::ObjectPtr<GtkAdjustment>::ref(gtk_scrolled_window_get_vadjustment(scrolled))) {
    // The wheel, the scroll bar, a key and a click, before the view sees them.
    GtkEventController* raw = gtk_event_controller_legacy_new();
    gtk_event_controller_set_propagation_phase(raw, GTK_PHASE_CAPTURE);
    acted_ = gtkx::connect<gboolean(GtkEventControllerLegacy*, GdkEvent*)>(
        raw, "event", [this](GtkEventControllerLegacy*, GdkEvent* event) -> gboolean {
            switch (gdk_event_get_event_type(event)) {
            case GDK_BUTTON_PRESS:
            case GDK_KEY_PRESS:
            case GDK_SCROLL:
            case GDK_TOUCH_BEGIN:
            case GDK_TOUCHPAD_HOLD:
                let_go();
                break;
            default:
                break;
            }
            return FALSE;
        });
    gtk_widget_add_controller(GTK_WIDGET(scrolled), raw); // takes it over
    scrolled_ = gtkx::connect<void(GtkAdjustment*)>(scroll_.get(), "value-changed",
                                                    [this](GtkAdjustment*) { hold(); });
    grown_ = gtkx::connect<void(GtkAdjustment*)>(scroll_.get(), "changed",
                                                 [this](GtkAdjustment*) { hold(); });
}

ViewPosition ViewPlace::position() const {
    if (wanted_) {
        return *wanted_;
    }
    GtkTextBuffer* text = gtk_text_view_get_buffer(view_); // borrowed
    ViewPosition position;
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_mark(text, &at, gtk_text_buffer_get_insert(text));
    position.line = gtk_text_iter_get_line(&at);
    position.line_offset = gtk_text_iter_get_line_offset(&at);
    GdkRectangle visible;
    gtk_text_view_get_visible_rect(view_, &visible);
    gtk_text_view_get_iter_at_location(view_, &at, 0, visible.y);
    gtk_text_view_backward_display_line_start(view_, &at);
    int y = row_top(at);
    GtkTextIter next = at;
    if (y < visible.y && gtk_text_view_forward_display_line(view_, &next)) {
        gtk_text_view_backward_display_line_start(view_, &next);
        const int below = row_top(next);
        if (below >= visible.y && below < visible.y + visible.height) {
            at = next;
            y = below;
        }
    }
    position.top_line = gtk_text_iter_get_line(&at);
    position.top_offset = gtk_text_iter_get_line_offset(&at);
    position.above = std::max(0, y - visible.y);
    return position;
}

void ViewPlace::put_back(const ViewPosition& position, bool scroll) {
    GtkTextBuffer* text = gtk_text_view_get_buffer(view_); // borrowed
    const GtkTextIter cursor = iter_at(text, position.line, position.line_offset);
    moving_ = true;
    gtk_text_buffer_place_cursor(text, &cursor);
    moving_ = false;
    wanted_ = position;
    holding_ = scroll;
    if (VERMILION_IS_CODE_VIEW(view_)) { // typewriter mode may hold the line in another way
        CodeView::of(GTK_WIDGET(view_)).arrival().forget();
    }
    if (scroll) {
        go(kTries);
    }
}

void ViewPlace::let_go() {
    wanted_.reset();
    holding_ = false;
}

// The first row of a line begins where the line does, whatever the height of its characters.
int ViewPlace::row_top(const GtkTextIter& row) const {
    if (gtk_text_iter_starts_line(&row) != FALSE) {
        int y = 0;
        gtk_text_view_get_line_yrange(view_, &row, &y, nullptr);
        return y;
    }
    GdkRectangle place;
    gtk_text_view_get_iter_location(view_, &row, &place);
    return place.y;
}

// Whether the rows that will be in view have their heights, and those just above them.
bool ViewPlace::measured() const {
    const GtkTextIter top =
        iter_at(gtk_text_view_get_buffer(view_), wanted_->top_line, wanted_->top_offset);
    const auto height_of = [this](const GtkTextIter& line) {
        int y = 0;
        int height = 0;
        gtk_text_view_get_line_yrange(view_, &line, &y, &height);
        return height;
    };
    GtkTextIter line = top;
    for (int above = wanted_->above; above > 0 && gtk_text_iter_backward_line(&line);) {
        const int height = height_of(line);
        if (height == 0) {
            return false;
        }
        above -= height;
    }
    line = top;
    for (double room = gtk_adjustment_get_page_size(scroll_.get()); room > 0;) {
        const int height = height_of(line);
        if (height == 0) {
            return false;
        }
        room -= height;
        if (!gtk_text_iter_forward_line(&line)) {
            break;
        }
    }
    return true;
}

// GTK is sent to the row, so that it measures the lines around it, which it does before the next
// drawing. It would then fly there from the first line; hold() takes it there at once. When a
// drawing is due just now, GTK first corrects the scroll bar for the new text and drops the step
// that would have gone to the row (gtk_text_view_value_changed()): then it is asked once more.
void ViewPlace::go(int tries) {
    constexpr int kAfterMeasuring = GTK_PRIORITY_RESIZE - 1; // GTK measures one step before
    GtkTextBuffer* text = gtk_text_view_get_buffer(view_);   // borrowed
    const GtkTextIter top = iter_at(text, wanted_->top_line, wanted_->top_offset);
    GtkTextMark* mark = gtk_text_buffer_create_mark(text, nullptr, &top, TRUE);
    gtk_text_view_scroll_to_mark(view_, mark, 0.0, TRUE, 0.0, 0.0);
    gtk_text_mark_set_visible(mark, TRUE);   // a cursor to draw: GTK takes the step again
    gtk_text_buffer_delete_mark(text, mark); // GTK has made its own
    tries_ = tries - 1;
    g_idle_add_full(
        kAfterMeasuring,
        [](gpointer ticket) -> gboolean {
            ViewPlace* self = gtkx::AsyncGuard<ViewPlace>::take(ticket);
            if (self == nullptr || !self->holding_) {
                return G_SOURCE_REMOVE;
            }
            if (self->tries_ > 0 && !self->measured()) {
                self->go(self->tries_);
            } else {
                self->hold();
            }
            return G_SOURCE_REMOVE;
        },
        guard_.ticket(), nullptr);
}

// Again whenever GTK has measured more: the rows above come later, and push the text down.
void ViewPlace::hold() {
    if (!holding_ || moving_ || gtk_adjustment_get_page_size(scroll_.get()) < 1) {
        return;
    }
    if (!measured()) {
        return; // the next scroll or the next lines tell of it
    }
    const GtkTextIter top =
        iter_at(gtk_text_view_get_buffer(view_), wanted_->top_line, wanted_->top_offset);
    const double last = std::max(0.0, gtk_adjustment_get_upper(scroll_.get()) -
                                          gtk_adjustment_get_page_size(scroll_.get()));
    const double there = std::clamp<double>(row_top(top) - wanted_->above, 0.0, last);
    moving_ = true;
    gtk_adjustment_set_value(scroll_.get(), there); // ends GTK's own way there, too
    moving_ = false;
}

void show_cursor(GtkTextView* view) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
    GtkTextIter cursor;
    gtk_text_buffer_get_iter_at_mark(buffer, &cursor, gtk_text_buffer_get_insert(buffer));
    bring_into_view(view, cursor, {0.1});
}

} // namespace vermilion::ui
