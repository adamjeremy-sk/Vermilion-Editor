// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// CodeView: what follows when other lines come into view, and the offset by which GTK draws.

#include <gtk/gtk.h>

#include <utility>

#include "gtkx/signal.h"
#include "ui/code_view.h"

namespace vermilion::ui {

// In a turn of the main loop of its own, ahead of GTK's: GTK has to lay out again what the colours
// change, and does so before it draws. Put on while it draws, they would have it lay out lines, and
// scroll, in the middle of that, and a part of the old picture would stay.
void CodeView::show_soon() {
    if (soon_ == 0) {
        soon_ = g_idle_add_full(
            G_PRIORITY_HIGH_IDLE,
            [](gpointer data) -> gboolean {
                auto* code = static_cast<CodeView*>(data);
                code->soon_ = 0;
                code->show_colours();
                code->mind_selection();
                if (std::exchange(code->draw_again_, false)) {
                    // With the scroll bars around it, whose sliders were left out.
                    GtkWidget* view = GTK_WIDGET(code->view_);
                    GtkWidget* parent = gtk_widget_get_parent(view); // borrowed
                    gtk_widget_queue_resize(parent != nullptr ? parent : view);
                    gtk_widget_queue_draw(view);
                }
                return G_SOURCE_REMOVE;
            },
            this, nullptr); // the destructor removes it
    }
}

// Other lines come into view with a scroll, and with another size of the view or of the text. When
// that happens in the middle of a drawing, half of the drawing is of the old place: another one.
void CodeView::take_adjustment() {
    GtkAdjustment* scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view_)); // borrowed
    const auto changed = [this](GtkAdjustment*) {
        draw_again_ = draw_again_ || drawing_;
        show_soon();
    };
    if (scroll != nullptr) {
        scrolled_ = gtkx::connect<void(GtkAdjustment*)>(scroll, "value-changed", changed);
        resized_ = gtkx::connect<void(GtkAdjustment*)>(scroll, "changed", changed);
    }
}

// GTK 4.14 keeps, beside the scroll bar's value, an offset of its own by which it draws. When lines
// above the view get another height, it moves its offset and sets the value after it. Where the
// value stays as it is, because the text has become short enough to fit, nobody corrects the
// offset: the view showed its last line at the top, or nothing. The signal makes GTK take the value
// again.
void CodeView::mend_offset() {
    GtkAdjustment* scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(view_)); // borrowed
    if (scroll == nullptr) {
        return;
    }
    GdkRectangle seen;
    gtk_text_view_get_visible_rect(view_, &seen);
    const int value = static_cast<int>(gtk_adjustment_get_value(scroll));
    if (seen.y != value - gtk_text_view_get_top_margin(view_)) {
        g_signal_emit_by_name(scroll, "value-changed");
    }
}

} // namespace vermilion::ui
