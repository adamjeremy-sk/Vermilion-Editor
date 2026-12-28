// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The widget's class: how it is laid out, drawn and scrolled.

#include <utility>

#include "ui/own_view.h"
#include "ui/own_view_accessible.h"
#include "ui/own_view_input.h"
#include "ui/own_view_parts.h"

using vermilion::LineRoom;
using vermilion::TextLayout;

static void accessible_text(GtkAccessibleTextInterface* functions) {
    vermilion::ui::own_view_accessible_text(functions);
}

G_DEFINE_FINAL_TYPE_WITH_CODE(VermilionOwnView, vermilion_own_view, GTK_TYPE_WIDGET,
                              G_IMPLEMENT_INTERFACE(GTK_TYPE_SCROLLABLE, nullptr)
                                  G_IMPLEMENT_INTERFACE(GTK_TYPE_ACCESSIBLE_TEXT, accessible_text))

namespace {

enum Property { kAcross = 1, kDown, kAcrossPolicy, kDownPolicy };

using Parts = vermilion::ui::OwnViewParts;

Parts& parts_of(gpointer view) {
    return *VERMILION_OWN_VIEW(view)->parts;
}

// Where the cursor is in the view: a letter that is typed over is covered, and among unfinished
// letters it stands where the input method says.
vermilion::ui::ViewCursor::Place cursor_place(Parts& parts, int cursor) {
    TextLayout& layout = *parts.layout;
    const bool unfinished = layout.unfinished().characters > 0;
    const TextLayout::Spot spot =
        unfinished ? layout.spot_in_unfinished(parts.typing->unfinished_cursor())
                   : TextLayout::Spot{layout.row_of(cursor), layout.x_of(cursor)};
    const TextLayout::Row top = parts.scroll.top();
    const auto rows = static_cast<double>(layout.rows_above(spot.row.line) + spot.row.row -
                                          layout.rows_above(top.line) - top.row);
    vermilion::ui::ViewCursor::Place place{parts.scroll.left() + spot.x, rows * parts.height,
                                           parts.height, 0};
    if (parts.typing->overwrite() && parts.typing->editable() && !unfinished) {
        const std::shared_ptr<const vermilion::LineLayout> line = layout.line(spot.row.line);
        const int here = cursor - parts.text->line_start(spot.row.line);
        for (const auto& letter : line->stretches(spot.row.row, here, line->next(here))) {
            place.x = parts.scroll.left() + letter.x;
            place.letter = letter.width;
        }
        place.letter = place.letter > 0 ? place.letter : parts.height / 2; // behind the last one
    }
    return place;
}

void draw_cursor(Parts& parts, GtkSnapshot* snapshot) {
    if (parts.drag->place() >= 0) { // where what is dragged would go
        vermilion::ui::ViewCursor::Place there = cursor_place(parts, parts.drag->place());
        there.letter = 0;
        parts.cursor.paint_still(snapshot, there);
    }
    if (!parts.cursor.on()) {
        return;
    }
    const vermilion::ui::ViewCursor::Place place =
        cursor_place(parts, parts.text->selection().cursor);
    if (place.y < 0 || place.y >= gtk_widget_get_height(parts.view)) {
        return;
    }
    if (parts.text->selection().empty() || parts.layout->unfinished().characters > 0) {
        parts.cursor.paint(snapshot, place);
    }
    parts.typing->cursor_at(
        {static_cast<int>(place.x), static_cast<int>(place.y), 1, static_cast<int>(place.height)});
}

void snapshot(GtkWidget* view, GtkSnapshot* snapshot) {
    Parts& parts = parts_of(view);
    const int beside = parts.scroll.beside();
    const graphene_rect_t whole = GRAPHENE_RECT_INIT(
        static_cast<float>(beside), 0, static_cast<float>(gtk_widget_get_width(view) - beside),
        static_cast<float>(gtk_widget_get_height(view)));
    gtk_snapshot_push_clip(snapshot, &whole);
    parts.painter.paint(view, snapshot, *parts.text, *parts.layout,
                        {parts.scroll.top(), parts.scroll.left(), parts.height, parts.baseline},
                        parts.selection.colours());
    draw_cursor(parts, snapshot);
    gtk_snapshot_pop(snapshot);
    if (parts.gutter != nullptr) {
        gtk_widget_snapshot_child(view, parts.gutter, snapshot);
    }
}

// The gutter shows the lines beside the text, so it is drawn again whenever they may have moved.
void allocate_gutter(Parts& parts, int height) {
    int width = 0;
    if (parts.gutter != nullptr) {
        gtk_widget_measure(parts.gutter, GTK_ORIENTATION_HORIZONTAL, -1, &width, nullptr, nullptr,
                           nullptr);
        const GtkAllocation area{0, 0, width, height};
        gtk_widget_size_allocate(parts.gutter, &area, -1);
        gtk_widget_queue_draw(parts.gutter);
    }
    parts.scroll.set_beside(width);
}

void size_allocate(GtkWidget* view, int, int height, int) {
    Parts& parts = parts_of(view);
    allocate_gutter(parts, height);
    parts.selection.place();
    LineRoom room = parts.layout->room();
    room.width = parts.scroll.room();
    if (room.width != parts.layout->room().width) {
        parts.layout->set_room(room);
        parts.scroll.rows_changed();
    }
    if (parts.painter.looks().prepare) {
        const int first = parts.scroll.top().line;
        parts.painter.looks().prepare(first, first + parts.scroll.whole_rows() + 1);
    }
    parts.scroll.allocate();
    vermilion::ui::place_own_view_menu(view);
}

void measure(GtkWidget*, GtkOrientation, int, int* minimum, int* natural, int* minimum_baseline,
             int* natural_baseline) {
    *minimum = 1;
    *natural = 1; // it is for a scrolled window, which gives it what there is
    *minimum_baseline = -1;
    *natural_baseline = -1;
}

// The font, or another thing that widths depend on.
void look_again(GtkWidget* view) {
    Parts& parts = parts_of(view);
    parts.layout->set_room(vermilion::ui::own_view_room(parts));
    parts.layout->measure_again();
    parts.scroll.rows_changed();
    if (parts.font_told) {
        parts.font_told();
    }
}

void css_changed(GtkWidget* view, GtkCssStyleChange* change) {
    GTK_WIDGET_CLASS(vermilion_own_view_parent_class)->css_changed(view, change);
    if (parts_of(view).layout) {
        look_again(view);
    }
}

void system_setting_changed(GtkWidget* view, GtkSystemSetting setting) {
    GTK_WIDGET_CLASS(vermilion_own_view_parent_class)->system_setting_changed(view, setting);
    if (setting != GTK_SYSTEM_SETTING_DISPLAY && parts_of(view).layout) {
        look_again(view);
    }
}

void set_property(GObject* object, guint id, const GValue* value, GParamSpec* spec) {
    Parts& parts = parts_of(object);
    switch (id) {
    case kAcross:
        parts.scroll.set_adjustment(GTK_ORIENTATION_HORIZONTAL,
                                    GTK_ADJUSTMENT(g_value_get_object(value)));
        break;
    case kDown:
        parts.scroll.set_adjustment(GTK_ORIENTATION_VERTICAL,
                                    GTK_ADJUSTMENT(g_value_get_object(value)));
        break;
    case kAcrossPolicy:
        parts.across_policy = static_cast<GtkScrollablePolicy>(g_value_get_enum(value));
        break;
    case kDownPolicy:
        parts.down_policy = static_cast<GtkScrollablePolicy>(g_value_get_enum(value));
        break;
    default:
        G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, spec);
    }
}

void get_property(GObject* object, guint id, GValue* value, GParamSpec* spec) {
    Parts& parts = parts_of(object);
    switch (id) {
    case kAcross:
        g_value_set_object(value, parts.scroll.adjustment(GTK_ORIENTATION_HORIZONTAL));
        break;
    case kDown:
        g_value_set_object(value, parts.scroll.adjustment(GTK_ORIENTATION_VERTICAL));
        break;
    case kAcrossPolicy:
        g_value_set_enum(value, parts.across_policy);
        break;
    case kDownPolicy:
        g_value_set_enum(value, parts.down_policy);
        break;
    default:
        G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, spec);
    }
}

void dispose(GObject* object) {
    Parts& parts = parts_of(object);
    if (const std::function<void()> going = std::exchange(parts.going, nullptr)) {
        going();
    }
    parts.font_told = nullptr;
    vermilion::ui::drop_own_view_input(parts.view);
    vermilion::ui::drop_own_view_accessible(parts.view);
    parts.scroll.drop_adjustments();
    parts.painter.forget();
    parts.painter.set_looks({});
    parts.selection.drop();
    parts.cursor.drop();
    parts.typing->drop();
    parts.clipboard->drop();
    parts.drag->drop();
    g_clear_pointer(&parts.gutter, gtk_widget_unparent);
    parts.edited.reset();
    parts.selected.reset();
    G_OBJECT_CLASS(vermilion_own_view_parent_class)->dispose(object);
}

void finalize(GObject* object) {
    delete VERMILION_OWN_VIEW(object)->parts;
    G_OBJECT_CLASS(vermilion_own_view_parent_class)->finalize(object);
}

} // namespace

static void vermilion_own_view_class_init(VermilionOwnViewClass* klass) {
    GObjectClass* object = G_OBJECT_CLASS(klass);
    object->set_property = set_property;
    object->get_property = get_property;
    object->dispose = dispose;
    object->finalize = finalize;
    GtkWidgetClass* widget = GTK_WIDGET_CLASS(klass);
    widget->snapshot = snapshot;
    widget->size_allocate = size_allocate;
    widget->measure = measure;
    widget->css_changed = css_changed;
    widget->system_setting_changed = system_setting_changed;
    g_object_class_override_property(object, kAcross, "hadjustment");
    g_object_class_override_property(object, kDown, "vadjustment");
    g_object_class_override_property(object, kAcrossPolicy, "hscroll-policy");
    g_object_class_override_property(object, kDownPolicy, "vscroll-policy");
    gtk_widget_class_set_css_name(widget, "textview"); // the looks of a text view are its own
    vermilion::ui::install_own_view_actions(widget);
    gtk_widget_class_set_accessible_role(widget, GTK_ACCESSIBLE_ROLE_TEXT_BOX);
}

static void vermilion_own_view_init(VermilionOwnView* self) {
    self->parts = new vermilion::ui::OwnViewParts(GTK_WIDGET(self));
    gtk_widget_set_focusable(GTK_WIDGET(self), TRUE);
}
