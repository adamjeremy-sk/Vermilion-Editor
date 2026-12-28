// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The blinking is GTK's: there, fading out, gone, fading in, each a quarter of the time.

#include "ui/view_cursor.h"

#include <algorithm>
#include <cmath>

namespace vermilion::ui {

namespace {

struct Settings {
    gboolean blinks = TRUE;
    int time = 1200;      // milliseconds from one time to the next
    int gives_up = 10;    // seconds
    double aspect = 0.04; // of its width to its height
};

Settings settings_of(GtkWidget* view) {
    Settings all;
    g_object_get(gtk_widget_get_settings(view), "gtk-cursor-blink", &all.blinks,
                 "gtk-cursor-blink-time", &all.time, "gtk-cursor-blink-timeout", &all.gives_up,
                 "gtk-cursor-aspect-ratio", &all.aspect, nullptr);
    return all;
}

double strength_at(double phase) {
    if (phase < 0.25) {
        return 1;
    }
    if (phase < 0.5) {
        return 1 - 4 * (phase - 0.25);
    }
    return phase < 0.75 ? 0 : 4 * (phase - 0.75);
}

} // namespace

ViewCursor::ViewCursor(GtkWidget* view) : view_(view) {
    for (const char* news : {"notify::has-focus", "map", "unmap"}) {
        g_signal_connect_swapped(view_, news, G_CALLBACK(+[](ViewCursor* self) { self->rest(); }),
                                 this);
    }
}

void ViewCursor::drop() {
    if (view_ != nullptr) {
        stop();
        g_signal_handlers_disconnect_by_data(view_, this);
        view_ = nullptr;
    }
}

void ViewCursor::stop() {
    if (tick_ != 0) {
        gtk_widget_remove_tick_callback(view_, tick_);
        tick_ = 0;
    }
}

bool ViewCursor::seen() const {
    return on_ && view_ != nullptr && gtk_widget_get_mapped(view_) != FALSE &&
           (anywhere_ || gtk_widget_has_focus(view_) != FALSE);
}

void ViewCursor::set_on(bool on) {
    if (on != on_) {
        on_ = on;
        rest();
    }
}

void ViewCursor::set_colour(std::optional<GdkRGBA> colour) {
    colour_ = colour;
    if (view_ != nullptr) {
        gtk_widget_queue_draw(view_);
    }
}

void ViewCursor::rest() {
    if (view_ == nullptr) {
        return;
    }
    strength_ = 1;
    const Settings settings = settings_of(view_);
    // Half a turn longer, so that it does not flicker between two keys.
    since_ = g_get_monotonic_time() + settings.time * G_TIME_SPAN_MILLISECOND / 2;
    look();
    gtk_widget_queue_draw(view_);
}

void ViewCursor::look() {
    const Settings settings = settings_of(view_);
    const bool blinks = seen() && settings.blinks != FALSE && settings.time > 0;
    if (!blinks) {
        stop();
    } else if (tick_ == 0) {
        tick_ = gtk_widget_add_tick_callback(view_, tick, this, nullptr);
    }
}

gboolean ViewCursor::tick(GtkWidget* view, GdkFrameClock* /*clock*/, gpointer cursor) {
    auto& self = *static_cast<ViewCursor*>(cursor);
    const Settings settings = settings_of(view);
    const gint64 passed = g_get_monotonic_time() - self.since_;
    double strength = 1;
    const bool done = !self.seen() || settings.blinks == FALSE || settings.time <= 0 ||
                      passed > settings.gives_up * G_USEC_PER_SEC;
    if (!done && passed > 0) {
        const double turns =
            static_cast<double>(passed) / (settings.time * G_TIME_SPAN_MILLISECOND);
        strength = strength_at(turns - std::floor(turns));
    }
    if (strength != self.strength_) {
        self.strength_ = strength;
        gtk_widget_queue_draw(view);
    }
    if (done) {
        self.tick_ = 0;
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

void ViewCursor::paint(GtkSnapshot* snapshot, const Place& place) const {
    if (seen() && strength_ > 0) {
        paint_at(snapshot, place, strength_);
    }
}

void ViewCursor::paint_still(GtkSnapshot* snapshot, const Place& place) const {
    paint_at(snapshot, place, 1);
}

void ViewCursor::paint_at(GtkSnapshot* snapshot, const Place& place, double strength) const {
    GdkRGBA colour;
    if (colour_.has_value()) {
        colour = *colour_;
    } else {
        gtk_widget_get_color(view_, &colour);
    }
    colour.alpha *= static_cast<float>(strength);
    double x = place.x;
    double width = place.letter;
    if (width > 0) {
        colour.alpha *= 0.5F; // the letter is read through it
    } else {
        width = std::floor(place.height * settings_of(view_).aspect) + 1;
        // Blanks at the end of a row can hang over the edge, and the cursor behind them.
        x = std::round(std::clamp(x - std::floor(width / 2), 0.0,
                                  std::max(0.0, gtk_widget_get_width(view_) - width)));
    }
    const graphene_rect_t area =
        GRAPHENE_RECT_INIT(static_cast<float>(x), static_cast<float>(place.y),
                           static_cast<float>(width), static_cast<float>(place.height));
    gtk_snapshot_append_color(snapshot, &colour, &area);
}

} // namespace vermilion::ui
