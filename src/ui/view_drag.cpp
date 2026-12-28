// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// GTK's drag source and drop target around the edits of the text.

#include "ui/view_drag.h"

#include <array>
#include <cstdio>

#include "flow/code_edit_step.h"
#include "gtkx/string.h"
#include "ui/own_view.h"
#include "ui/own_view_input.h"
#include "ui/row_scroll.h"
#include "ui/view_clipboard.h"
#include "ui/view_cursor.h"
#include "ui/view_typing.h"

namespace vermilion::ui {

namespace {

constexpr guint kRowTime = 50; // milliseconds a row, while something is held at the edge

std::string colour_text(const GdkRGBA& colour) {
    if (colour.alpha != 1.0F) {
        return gtkx::take_string(gdk_rgba_to_string(&colour));
    }
    const auto part = [](float share) { return static_cast<int>(share * 255.0F + 0.5F); };
    std::array<char, 8> hex{};
    std::snprintf(hex.data(), hex.size(), "#%02X%02X%02X", part(colour.red), part(colour.green),
                  part(colour.blue));
    return hex.data();
}

// The first letters of the text, at the mouse.
void set_icon(GdkDrag* drag, const OwnText& text) {
    constexpr int kMost = 200;
    const TextSelection selection = text.selection();
    const int to = std::min(selection.end(), selection.start() + kMost);
    GtkWidget* label = gtk_label_new(text.piece(selection.start(), to).c_str());
    gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(label), 40);
    gtk_label_set_lines(GTK_LABEL(label), 5);
    gtk_drag_icon_set_child(GTK_DRAG_ICON(gtk_drag_icon_get_for_drag(drag)), label);
}

} // namespace

ViewDrag::ViewDrag(GtkWidget* view, OwnText& text) : view_(view), text_(text) {
    GtkDragSource* source = gtk_drag_source_new();
    g_signal_connect(source, "prepare",
                     G_CALLBACK(+[](GtkDragSource* from, double x, double y,
                                    gpointer self) -> GdkContentProvider* {
                         const auto& drag = *static_cast<ViewDrag*>(self);
                         if (!own_view_may_drag(drag.view_) || !drag.on_selected(x, y)) {
                             return nullptr; // the mouse selects
                         }
                         const bool editable = own_view_typing(drag.view_).editable();
                         gtk_drag_source_set_actions(
                             from,
                             static_cast<GdkDragAction>(editable ? GDK_ACTION_COPY | GDK_ACTION_MOVE
                                                                 : GDK_ACTION_COPY));
                         return own_view_clipboard(drag.view_).selected().release();
                     }),
                     this);
    g_signal_connect(source, "drag-begin",
                     G_CALLBACK(+[](GtkDragSource*, GdkDrag* drag, gpointer self) {
                         set_icon(drag, static_cast<ViewDrag*>(self)->text_);
                         static_cast<ViewDrag*>(self)->begin_own();
                     }),
                     this);
    g_signal_connect(source, "drag-end",
                     G_CALLBACK(+[](GtkDragSource*, GdkDrag*, gboolean take_away, gpointer self) {
                         static_cast<ViewDrag*>(self)->end_own(take_away != FALSE);
                     }),
                     this);
    gtk_widget_add_controller(view_, GTK_EVENT_CONTROLLER(source));

    GtkDropTarget* target = gtk_drop_target_new(
        G_TYPE_INVALID, static_cast<GdkDragAction>(GDK_ACTION_COPY | GDK_ACTION_MOVE));
    GType types[] = {GDK_TYPE_RGBA, G_TYPE_STRING};
    gtk_drop_target_set_gtypes(target, types, G_N_ELEMENTS(types));
    const auto over = +[](GtkDropTarget* here, double x, double y, gpointer self) {
        return static_cast<ViewDrag*>(self)->over(gtk_drop_target_get_current_drop(here), x, y);
    };
    g_signal_connect(target, "enter", G_CALLBACK(over), this);
    g_signal_connect(target, "motion", G_CALLBACK(over), this);
    g_signal_connect_swapped(target, "leave", G_CALLBACK(+[](ViewDrag* self) { self->leave(); }),
                             this);
    g_signal_connect(target, "drop",
                     G_CALLBACK(+[](GtkDropTarget* here, const GValue* value, double x, double y,
                                    gpointer self) -> gboolean {
                         auto& drag = *static_cast<ViewDrag*>(self);
                         GdkDrop* drop = gtk_drop_target_get_current_drop(here);
                         const bool moves = drag.over(drop, x, y) == GDK_ACTION_MOVE;
                         const int at = drag.place_;
                         drag.leave();
                         const bool colour = G_VALUE_HOLDS(value, GDK_TYPE_RGBA);
                         const auto* of =
                             colour ? static_cast<const GdkRGBA*>(g_value_get_boxed(value))
                                    : nullptr;
                         const char* text = colour ? nullptr : g_value_get_string(value);
                         return drag.put_down(at,
                                              of != nullptr     ? colour_text(*of)
                                              : text != nullptr ? std::string(text)
                                                                : std::string(),
                                              moves)
                                    ? TRUE
                                    : FALSE;
                     }),
                     this);
    gtk_widget_add_controller(view_, GTK_EVENT_CONTROLLER(target));
}

void ViewDrag::drop() {
    if (timer_ != 0) {
        g_source_remove(timer_);
        timer_ = 0;
    }
    own_.reset();
    view_ = nullptr;
}

bool ViewDrag::on_selected(double x, double y) const {
    const TextSelection selection = text_.selection();
    if (selection.empty() || x < own_view_scroll(view_).beside()) {
        return false;
    }
    // Only on letters: behind the end of a line a press sets the cursor.
    TextLayout& layout = own_view_layout(view_);
    const TextLayout::Row row = own_view_row_at(view_, y);
    const auto line = layout.line(row.line);
    const int start = text_.line_start(row.line);
    const double across = x - own_view_scroll(view_).left();
    for (const LineLayout::Stretch& one :
         line->stretches(row.row, selection.start() - start, selection.end() - start)) {
        if (across >= one.x && across < one.x + one.width) {
            return y >= 0 && own_view_line_at(view_, y) == row.line;
        }
    }
    return false;
}

GdkDragAction ViewDrag::over(GdkDrop* drop, double x, double y) {
    y_ = y;
    place_ = own_view_typing(view_).editable() ? own_view_place_at(view_, x, y) : -1;
    gtk_widget_queue_draw(view_);
    if (place_ < 0 || drop == nullptr) {
        return static_cast<GdkDragAction>(0);
    }
    if (timer_ == 0) {
        timer_ = g_timeout_add(kRowTime, scroll_on, this);
    }
    const GdkDragAction offered = gdk_drop_get_actions(drop);
    if (own_ && (offered & GDK_ACTION_MOVE) != 0) {
        return GDK_ACTION_MOVE;
    }
    return (offered & GDK_ACTION_COPY) != 0 ? GDK_ACTION_COPY : GDK_ACTION_MOVE;
}

void ViewDrag::leave() {
    if (timer_ != 0) {
        g_source_remove(timer_);
        timer_ = 0;
    }
    place_ = -1;
    gtk_widget_queue_draw(view_);
}

// Held at the first or the last row, the text goes on under it.
gboolean ViewDrag::scroll_on(gpointer drag) {
    const auto& self = *static_cast<ViewDrag*>(drag);
    const double row = own_view_row_height(self.view_);
    const int rows = self.y_ < row ? -1 : self.y_ > gtk_widget_get_height(self.view_) - row ? 1 : 0;
    if (rows != 0) {
        RowScroll& scroll = own_view_scroll(self.view_);
        scroll.put_at_top(own_view_layout(self.view_).moved(scroll.top(), rows));
    }
    return G_SOURCE_CONTINUE;
}

void ViewDrag::begin_own() {
    const TextSelection selection = text_.selection();
    own_ = std::make_unique<FollowedRange>(text_, selection.start(), selection.end());
    own_text_ = text_.piece(selection.start(), selection.end());
    own_length_ = selection.end() - selection.start();
}

std::optional<TextSelection> ViewDrag::own_now() const {
    if (!own_ || own_->gone() || own_->to() - own_->from() < own_length_) {
        return std::nullopt;
    }
    for (const int from : {own_->from(), own_->to() - own_length_}) {
        if (text_.piece(from, from + own_length_) == own_text_) {
            return TextSelection{from, from + own_length_};
        }
    }
    return std::nullopt;
}

// Moved to another place it is taken from here: what was moved within the text has gone already.
void ViewDrag::end_own(bool take_away) {
    if (view_ != nullptr && take_away && own_view_typing(view_).editable()) {
        if (const std::optional<TextSelection> own = own_now()) {
            text_.replace(own->start(), own->end(), {});
        }
    }
    own_.reset();
    own_text_.clear();
}

bool ViewDrag::put_down(int at, const std::string& what, bool moves) {
    if (at < 0 || what.empty() || !own_view_typing(view_).editable()) {
        return false;
    }
    {
        const FollowedRange here(text_, at, at); // the letters that come now may stand before it
        own_view_typing(view_).end_unfinished();
        at = here.to();
    }
    const bool own = own_ != nullptr && moves;
    const std::optional<TextSelection> held = own ? own_now() : std::nullopt;
    if (own && (!held || (held->start() <= at && at <= held->end()))) {
        // Onto itself, or what was dragged is another text now and nothing is moved. GTK says
        // "moved" to the source even of a drop refused.
        own_.reset();
        return true;
    }
    {
        const OneStep step(text_);
        const int before = text_.characters();
        text_.replace(at, at, what);
        int end = at + text_.characters() - before;
        if (own) {
            const int from = at <= held->start() ? held->start() + end - at : held->start();
            const int to = from + own_length_;
            text_.replace(from, to, {});
            end = from < end ? end - (to - from) : end;
            own_.reset();
        }
        text_.select({end, end});
    }
    gtk_widget_grab_focus(view_);
    own_view_cursor(view_).rest();
    return true;
}

} // namespace vermilion::ui
