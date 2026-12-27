// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The gutter's widget: goes through the lines in view and has each column draw them.

#include "ui/text_gutter.h"

#include <algorithm>
#include <functional>
#include <utility>

G_DECLARE_FINAL_TYPE(VermilionTextGutter, vermilion_text_gutter, VERMILION, TEXT_GUTTER, GtkWidget)

namespace {

struct Parts {
    GtkTextView* view = nullptr; // borrowed: the gutter is a child of it
    std::vector<vermilion::ui::GutterColumn*> columns;
    std::function<const GdkRGBA*()> line_colour;
    double pointer_x = -1.0; // below 0: the pointer is not over the gutter
    double pointer_y = -1.0;
};

} // namespace

struct _VermilionTextGutter {
    GtkWidget parent_instance;
    Parts* parts;
};

G_DEFINE_FINAL_TYPE(VermilionTextGutter, vermilion_text_gutter, GTK_TYPE_WIDGET)

namespace {

using vermilion::ui::GutterColumn;
using vermilion::ui::GutterLine;

Parts& parts_of(GtkWidget* widget) {
    return *VERMILION_TEXT_GUTTER(widget)->parts;
}

int width_of(const Parts& parts) {
    int width = 0;
    for (const GutterColumn* column : parts.columns) {
        width += column->width();
    }
    return width;
}

void measure(GtkWidget* widget, GtkOrientation orientation, int /*for_size*/, int* minimum,
             int* natural, int* minimum_baseline, int* natural_baseline) {
    *minimum = orientation == GTK_ORIENTATION_HORIZONTAL ? width_of(parts_of(widget)) : 0;
    *natural = *minimum;
    *minimum_baseline = -1;
    *natural_baseline = -1;
}

// The height of the first row of a line that may be wrapped into several.
int first_row_height(GtkTextView* view, const GtkTextIter& line, int top, int height) {
    if (gtk_text_view_get_wrap_mode(view) == GTK_WRAP_NONE ||
        gtk_text_iter_ends_line(&line) != FALSE) {
        return height;
    }
    GdkRectangle row;
    gtk_text_view_get_iter_location(view, &line, &row);
    return (row.y - top) * 2 + row.height;
}

// The lines in view, from the top. GTK gives hidden ones no height, all at one place.
std::vector<GutterLine> lines_in_view(GtkTextView* view) {
    GdkRectangle visible;
    gtk_text_view_get_visible_rect(view, &visible);
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view); // borrowed
    GtkTextIter cursor;
    gtk_text_buffer_get_iter_at_mark(buffer, &cursor, gtk_text_buffer_get_insert(buffer));
    const int cursor_line = gtk_text_iter_get_line(&cursor);
    std::vector<GutterLine> lines;
    int y = visible.y;
    const int bottom = visible.y + visible.height;
    while (y < bottom || lines.empty()) {
        GtkTextIter at;
        gtk_text_view_get_line_at_y(view, &at, y, nullptr);
        GutterLine line;
        int top = 0;
        gtk_text_view_get_line_yrange(view, &at, &top, &line.height);
        line.number = gtk_text_iter_get_line(&at);
        if (line.height <= 0 || top + line.height <= y) {
            break; // behind the last line
        }
        line.top = top - visible.y;
        line.first_height = first_row_height(view, at, top, line.height);
        line.cursor = line.number == cursor_line;
        lines.push_back(line);
        y = top + line.height;
    }
    return lines;
}

bool active_and_nothing_selected(GtkTextView* view) {
    GtkRoot* root = gtk_widget_get_root(GTK_WIDGET(view)); // borrowed
    return gtk_text_buffer_get_has_selection(gtk_text_view_get_buffer(view)) == FALSE &&
           root != nullptr && GTK_IS_WINDOW(root) &&
           gtk_window_is_active(GTK_WINDOW(root)) != FALSE;
}

void draw_cursor_line(const Parts& parts, const std::vector<GutterLine>& lines, float width,
                      GtkSnapshot* snapshot) {
    const GdkRGBA* colour = parts.line_colour ? parts.line_colour() : nullptr;
    if (colour == nullptr || !active_and_nothing_selected(parts.view)) {
        return;
    }
    for (const GutterLine& line : lines) {
        if (line.cursor) {
            const graphene_rect_t area = GRAPHENE_RECT_INIT(0.0F, static_cast<float>(line.top),
                                                            width, static_cast<float>(line.height));
            gtk_snapshot_append_color(snapshot, colour, &area);
        }
    }
}

void snapshot_gutter(GtkWidget* widget, GtkSnapshot* snapshot) {
    const Parts& parts = parts_of(widget);
    const int width = gtk_widget_get_width(widget);
    if (parts.view == nullptr || width <= 0) {
        return;
    }
    const std::vector<GutterLine> lines = lines_in_view(parts.view);
    const auto wide = static_cast<float>(width);
    draw_cursor_line(parts, lines, wide, snapshot);
    const graphene_rect_t clip = GRAPHENE_RECT_INIT(
        0.0F, 0.0F, wide + static_cast<float>(gtk_text_view_get_left_margin(parts.view)),
        static_cast<float>(gtk_widget_get_height(widget)));
    gtk_snapshot_push_clip(snapshot, &clip);
    int left = 0;
    for (GutterColumn* column : parts.columns) {
        const int own = column->width();
        if (own <= 0) {
            continue;
        }
        const bool over = parts.pointer_x >= left && parts.pointer_x < left + own;
        column->begin(widget);
        gtk_snapshot_save(snapshot);
        const graphene_point_t at = GRAPHENE_POINT_INIT(static_cast<float>(left), 0.0F);
        gtk_snapshot_translate(snapshot, &at);
        for (GutterLine line : lines) {
            line.pointer =
                over && parts.pointer_y >= line.top && parts.pointer_y < line.top + line.height;
            column->draw(snapshot, line);
        }
        gtk_snapshot_restore(snapshot);
        left += own;
    }
    gtk_snapshot_pop(snapshot);
}

void on_pressed(GtkGestureClick* click, int presses, double x, double y, gpointer gutter) {
    const GdkModifierType keys =
        gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(click));
    if (vermilion::ui::text_gutter_press(GTK_WIDGET(gutter), x, y, presses, keys)) {
        gtk_gesture_set_state(GTK_GESTURE(click), GTK_EVENT_SEQUENCE_CLAIMED);
    }
}

void on_pointer(GtkEventControllerMotion* /*motion*/, double x, double y, gpointer gutter) {
    Parts& parts = parts_of(GTK_WIDGET(gutter));
    parts.pointer_x = x;
    parts.pointer_y = y;
    gtk_widget_queue_draw(GTK_WIDGET(gutter));
}

void on_pointer_gone(GtkEventControllerMotion* motion, gpointer gutter) {
    on_pointer(motion, -1.0, -1.0, gutter);
}

} // namespace

static void vermilion_text_gutter_finalize(GObject* object) {
    delete VERMILION_TEXT_GUTTER(object)->parts;
    G_OBJECT_CLASS(vermilion_text_gutter_parent_class)->finalize(object);
}

static void vermilion_text_gutter_class_init(VermilionTextGutterClass* klass) {
    G_OBJECT_CLASS(klass)->finalize = vermilion_text_gutter_finalize;
    GTK_WIDGET_CLASS(klass)->measure = measure;
    GTK_WIDGET_CLASS(klass)->snapshot = snapshot_gutter;
    gtk_widget_class_set_css_name(GTK_WIDGET_CLASS(klass), "gutter");
}

static void vermilion_text_gutter_init(VermilionTextGutter* self) {
    self->parts = new Parts;
    GtkGesture* click = gtk_gesture_click_new(); // the widget takes the controllers over
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
    g_signal_connect(click, "pressed", G_CALLBACK(on_pressed), self);
    gtk_widget_add_controller(GTK_WIDGET(self), GTK_EVENT_CONTROLLER(click));
    GtkEventController* motion = gtk_event_controller_motion_new();
    g_signal_connect(motion, "enter", G_CALLBACK(on_pointer), self);
    g_signal_connect(motion, "motion", G_CALLBACK(on_pointer), self);
    g_signal_connect(motion, "leave", G_CALLBACK(on_pointer_gone), self);
    gtk_widget_add_controller(GTK_WIDGET(self), motion);
}

namespace vermilion::ui {

GtkWidget* text_gutter_new(GtkTextView* view, std::vector<GutterColumn*> columns,
                           std::function<const GdkRGBA*()> line_colour) {
    auto* gutter = GTK_WIDGET(g_object_new(vermilion_text_gutter_get_type(), nullptr));
    Parts& parts = parts_of(gutter);
    parts.view = view;
    parts.columns = std::move(columns);
    parts.line_colour = std::move(line_colour);
    gtk_widget_set_vexpand(gutter, TRUE);
    return gutter;
}

void text_gutter_clear(GtkWidget* gutter) {
    parts_of(gutter) = Parts{};
    gtk_widget_queue_resize(gutter);
}

const std::vector<GutterColumn*>& text_gutter_columns(GtkWidget* gutter) {
    return parts_of(gutter).columns;
}

void text_gutter_measure(GtkWidget* gutter) {
    gtk_widget_queue_resize(gutter);
}

bool text_gutter_press(GtkWidget* gutter, double x, double y, int presses, GdkModifierType keys) {
    const Parts& parts = parts_of(gutter);
    int left = 0;
    for (GutterColumn* column : parts.columns) {
        const int width = column->width();
        if (width <= 0 || x < left || x >= left + width) {
            left += width;
            continue;
        }
        GdkRectangle visible;
        gtk_text_view_get_visible_rect(parts.view, &visible);
        const int place = visible.y + static_cast<int>(y);
        GtkTextIter line;
        gtk_text_view_get_line_at_y(parts.view, &line, place, nullptr);
        int top = 0;
        int height = 0;
        gtk_text_view_get_line_yrange(parts.view, &line, &top, &height);
        if (place < top || place > top + height ||
            !column->takes_click(gtk_text_iter_get_line(&line))) {
            return false;
        }
        column->clicked(line, presses, keys); // last: it may have this gutter cleared
        return true;
    }
    return false;
}

} // namespace vermilion::ui
