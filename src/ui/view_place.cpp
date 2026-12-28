// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// ViewPlace: the position read from the view, and put back into it.

#include "ui/view_place.h"

#include <algorithm>

#include "ui/own_view.h"
#include "ui/row_scroll.h"

namespace vermilion::ui {

ViewPlace::ViewPlace(GtkWidget* view, OwnText& text) : view_(view), text_(text) {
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
    gtk_widget_add_controller(gtk_widget_get_parent(view_), raw); // takes it over
}

ViewPosition ViewPlace::position() const {
    if (wanted_) {
        return *wanted_;
    }
    ViewPosition position;
    const int cursor = text_.selection().cursor;
    position.line = text_.line_of(cursor);
    position.line_offset = cursor - text_.line_start(position.line);
    const TextLayout::Row top = own_view_scroll(view_).top();
    position.top_line = top.line;
    position.top_offset = own_view_layout(view_).start_of(top) - text_.line_start(top.line);
    return position;
}

void ViewPlace::put_back(const ViewPosition& position, bool scroll) {
    const auto place_of = [this](int line, int offset) {
        const int last = text_.line_of(text_.characters());
        line = std::clamp(line, 0, last);
        const int end = line < last ? text_.line_start(line + 1) - 1 : text_.characters();
        return std::min(text_.line_start(line) + std::max(0, offset), end);
    };
    const int cursor = place_of(position.line, position.line_offset);
    moving_ = true;
    text_.select({cursor, cursor});
    moving_ = false;
    wanted_ = position;
    if (scroll) {
        const int top = place_of(position.top_line, position.top_offset);
        own_view_scroll(view_).put_at_top(own_view_layout(view_).row_of(top));
    }
}

} // namespace vermilion::ui
