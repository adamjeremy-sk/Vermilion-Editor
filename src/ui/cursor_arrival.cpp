// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// CursorArrival: waits until the lines round the place are measured, and goes there at once.

#include "ui/cursor_arrival.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "ui/code_view.h"
#include "ui/hidden_text.h"

namespace vermilion::ui {

namespace {

constexpr int kTries = 50;
constexpr unsigned kNextTryMs = 20;
constexpr unsigned kGlideMs = 300;  // GTK takes 200
constexpr unsigned kQuietMs = 1000; // measuring goes on in steps of a few milliseconds
constexpr int kAfterMeasuring = GTK_PRIORITY_RESIZE - 1; // GTK measures one step before
constexpr double kLongWayPages = 2.0;

void send(GtkTextView* view, GtkTextMark* mark, const CursorArrival::Standing& standing) {
    gtk_text_view_scroll_to_mark(view, mark, standing.margin, standing.align ? TRUE : FALSE,
                                 standing.align ? 0.5 : 0.0, standing.yalign);
}

// Where the scroll bar has to stand for `place`; nothing when it stands right.
std::optional<double> value_for(GtkTextView* view, const GtkTextIter& place,
                                const CursorArrival::Standing& standing) {
    GtkAdjustment* scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view)); // borrowed
    const double page = gtk_adjustment_get_page_size(scroll);
    const double value = gtk_adjustment_get_value(scroll);
    GdkRectangle at;
    gtk_text_view_get_iter_location(view, &place, &at);
    const double top = at.y + gtk_text_view_get_top_margin(view);
    const double bottom = top + at.height;
    const double margin = page * standing.margin;
    double there = value;
    if (standing.align) {
        there = top + (at.height - page) * standing.yalign;
    } else if (top < value) {
        there = top - margin;
    } else if (bottom > value + page) {
        there = bottom - page + margin;
    }
    const double last = std::max(0.0, gtk_adjustment_get_upper(scroll) - page);
    there = std::clamp(there, 0.0, last);
    // Where typewriter mode or the other pane of a comparison has a say too, a line does not
    // matter.
    const double near = standing.align ? std::max(1, at.height) : 1.0;
    return std::fabs(there - value) < near ? std::nullopt : std::optional<double>(there);
}

} // namespace

CursorArrival::~CursorArrival() {
    forget();
}

void CursorArrival::forget() {
    if (check_ != 0) {
        g_source_remove(check_);
        check_ = 0;
    }
    quiet_.stop();
    measuring_.disconnect();
    acting_.disconnect();
    watched_gone_.disconnect();
    if (watched_ != nullptr) {
        gtk_widget_remove_controller(watched_, watcher_);
        watched_ = nullptr;
        watcher_ = nullptr;
    }
    if (mark_) {
        if (gtk_text_mark_get_deleted(mark_.get()) == FALSE) {
            gtk_text_buffer_delete_mark(gtk_text_mark_get_buffer(mark_.get()), mark_.get());
        }
        mark_.reset();
    }
}

void CursorArrival::go(const GtkTextIter& place, const Standing& standing) {
    see_to(place, standing);
    send(view_, mark_.get(), standing);
}

void CursorArrival::see_to(const GtkTextIter& place, const Standing& standing) {
    forget();
    acted_ = false;
    mark_ = gtkx::ObjectPtr<GtkTextMark>::ref(
        gtk_text_buffer_create_mark(gtk_text_iter_get_buffer(&place), nullptr, &place, FALSE));
    standing_ = standing;
    first_ = true;
    tries_ = kTries;
    watch();
    check_in(0);
}

// The place is held while the text gets another height, and let go when the person acts: also in
// the other pane of a comparison, which this one follows.
void CursorArrival::watch() {
    quiet_.start(kQuietMs, [this] { forget(); });
    GtkAdjustment* scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view_)); // borrowed
    if (scroll != nullptr) {
        measuring_ = gtkx::connect<void(GtkAdjustment*)>(scroll, "changed", [this](GtkAdjustment*) {
            quiet_.start(kQuietMs, [this] { forget(); });
            if (check_ == 0) {
                check_in(0);
            }
        });
    }
    GtkRoot* root = gtk_widget_get_root(GTK_WIDGET(view_)); // borrowed
    if (root == nullptr) {
        return;
    }
    watched_ = GTK_WIDGET(root);
    watcher_ = gtk_event_controller_legacy_new(); // the window takes it over
    gtk_event_controller_set_propagation_phase(watcher_, GTK_PHASE_CAPTURE);
    acting_ = gtkx::connect<gboolean(GtkEventControllerLegacy*, GdkEvent*)>(
        watcher_, "event", [this](GtkEventControllerLegacy*, GdkEvent* event) -> gboolean {
            switch (gdk_event_get_event_type(event)) {
            case GDK_KEY_PRESS:
            case GDK_BUTTON_PRESS:
            case GDK_SCROLL:
            case GDK_TOUCH_BEGIN:
            case GDK_TOUCHPAD_HOLD:
                acted_ = true; // the controller goes later: not from its own signal
                quiet_.start(0, [this] { forget(); });
                break;
            default:
                break;
            }
            return GDK_EVENT_PROPAGATE;
        });
    gtk_widget_add_controller(watched_, watcher_);
    watched_gone_ = gtkx::connect<void(GtkWidget*)>(watched_, "destroy", [this](GtkWidget*) {
        watched_ = nullptr; // it takes the controller with it
        watcher_ = nullptr;
    });
}

void CursorArrival::check_in(unsigned ms) {
    if (check_ != 0) {
        g_source_remove(check_);
    }
    // this is safe: forget() removes the source before this object dies.
    check_ = ms == 0 ? g_idle_add_full(kAfterMeasuring, &CursorArrival::on_check, this, nullptr)
                     : g_timeout_add(ms, &CursorArrival::on_check, this);
}

gboolean CursorArrival::on_check(gpointer data) {
    auto* self = static_cast<CursorArrival*>(data);
    self->check_ = 0;
    self->check();
    return G_SOURCE_REMOVE;
}

// Whether the lines a page above and below `place` have their heights.
bool CursorArrival::measured(const GtkTextIter& place) const {
    GtkAdjustment* scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view_)); // borrowed
    for (const bool down : {false, true}) {
        GtkTextIter line = place;
        for (double room = gtk_adjustment_get_page_size(scroll); room > 0;) {
            int y = 0;
            int height = 0;
            gtk_text_view_get_line_yrange(view_, &line, &y, &height);
            if (height == 0 && !is_hidden(line)) {
                return false;
            }
            room -= height;
            const gboolean more =
                down ? gtk_text_iter_forward_line(&line) : gtk_text_iter_backward_line(&line);
            if (more == FALSE) {
                break;
            }
        }
    }
    return true;
}

void CursorArrival::check() {
    if (acted_ || !mark_ || gtk_text_mark_get_deleted(mark_.get()) != FALSE) {
        forget();
        return;
    }
    GtkAdjustment* scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view_)); // borrowed
    const double page = scroll != nullptr ? gtk_adjustment_get_page_size(scroll) : 0.0;
    if (page < 1.0) {
        return; // no window yet: GTK goes there once it has one
    }
    GtkTextIter place;
    gtk_text_buffer_get_iter_at_mark(gtk_text_mark_get_buffer(mark_.get()), &place, mark_.get());
    if (!measured(place)) {
        // GTK keeps the scroll until it measures, and it looks when the view gets its place anew.
        if (--tries_ > 0) {
            send(view_, mark_.get(), standing_);
            gtk_widget_queue_allocate(GTK_WIDGET(view_));
            check_in(kNextTryMs);
        }
        return;
    }
    const std::optional<double> there = value_for(view_, place, standing_);
    if (!there) {
        first_ = false;
        return;
    }
    if (std::exchange(first_, false) &&
        std::fabs(*there - gtk_adjustment_get_value(scroll)) < page * kLongWayPages) {
        check_in(kGlideMs);
        return;
    }
    gtk_adjustment_set_value(scroll, *there); // ends GTK's own way there, too
}

void bring_into_view(GtkTextView* view, const GtkTextIter& place,
                     const CursorArrival::Standing& standing) {
    if (VERMILION_IS_CODE_VIEW(view)) {
        CodeView::of(GTK_WIDGET(view)).arrival().go(place, standing);
        return;
    }
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
    GtkTextMark* mark = gtk_text_buffer_create_mark(buffer, nullptr, &place, FALSE);
    send(view, mark, standing);
    gtk_text_buffer_delete_mark(buffer, mark); // GTK has made its own
}

} // namespace vermilion::ui
