// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Keeps the row at the top, tells the scroll bars where that is, and paints from there down.

#include "ui/own_view.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>

#include "gtkx/object_ptr.h"
#include "ui/pango_measure.h"
#include "ui/row_painter.h"

namespace {

using vermilion::LineLayout;
using vermilion::LineRoom;
using vermilion::OwnText;
using vermilion::TextLayout;
using vermilion::gtkx::ObjectPtr;

constexpr double kEdge = 6; // left and right of the text
constexpr double kFar = 3;  // pages: a scroll beyond is a jump, not a walk

struct Parts {
    explicit Parts(GtkWidget* widget) : view(widget) {}

    GtkWidget* view;
    // Both are there once own_view_new() is done; GTK sets the adjustments before.
    OwnText* text = nullptr;
    std::unique_ptr<TextLayout> layout;
    std::unique_ptr<vermilion::EditedText::Listener> changing;
    std::unique_ptr<vermilion::EditedText::Listener> edited;
    std::unique_ptr<vermilion::EditedText::Listener> selected;

    bool wrap = true;
    int tab_blanks = 4;
    double height = 1;   // of a row
    double baseline = 0; // from the top of a row

    TextLayout::Row top;
    double rest = 0;         // what was scrolled beyond it: less than a row, and not drawn
    int top_place = 0;       // where that row begins in the text; it moves with the edits
    bool find_again = false; // the row at the top, by that place

    ObjectPtr<GtkAdjustment> across;
    ObjectPtr<GtkAdjustment> down;
    gulong across_changed = 0;
    gulong down_changed = 0;
    bool telling = false; // it is we who set them
    vermilion::ui::RowPainter painter;

    GtkScrollablePolicy across_policy = GTK_SCROLL_MINIMUM;
    GtkScrollablePolicy down_policy = GTK_SCROLL_MINIMUM;
};

} // namespace

G_BEGIN_DECLS
#define VERMILION_TYPE_OWN_VIEW (vermilion_own_view_get_type())
G_DECLARE_FINAL_TYPE(VermilionOwnView, vermilion_own_view, VERMILION, OWN_VIEW, GtkWidget)
G_END_DECLS

struct _VermilionOwnView {
    GtkWidget parent;
    Parts* parts;
};

G_DEFINE_FINAL_TYPE_WITH_CODE(VermilionOwnView, vermilion_own_view, GTK_TYPE_WIDGET,
                              G_IMPLEMENT_INTERFACE(GTK_TYPE_SCROLLABLE, nullptr))

namespace {

enum Property { kAcross = 1, kDown, kAcrossPolicy, kDownPolicy };

Parts& parts_of(gpointer view) {
    return *VERMILION_OWN_VIEW(view)->parts;
}

double page_of(const Parts& parts) {
    return std::max(1, gtk_widget_get_height(parts.view));
}

// The height and the baseline of every row, and the width of a tab: what the font says. A letter of
// another font can be taller; it then reaches into the row beside it, and all rows stay the same.
LineRoom room_of(Parts& parts) {
    const auto sample =
        ObjectPtr<PangoLayout>::adopt(gtk_widget_create_pango_layout(parts.view, "Ag"));
    int height = 0;
    pango_layout_get_pixel_size(sample.get(), nullptr, &height);
    parts.height = std::max(1, height);
    parts.baseline = pango_layout_get_baseline(sample.get()) / static_cast<double>(PANGO_SCALE);
    pango_layout_set_text(sample.get(), " ", 1);
    int blank = 0;
    pango_layout_get_size(sample.get(), &blank, nullptr);
    LineRoom room;
    room.width = std::max(0.0, gtk_widget_get_width(parts.view) - 2 * kEdge);
    room.tab = std::max(1.0, parts.tab_blanks * blank / static_cast<double>(PANGO_SCALE));
    room.wrap = parts.wrap;
    return room;
}

// The text at the top stays there when lines above it come and go, or the rows are others.
void find_top(Parts& parts) {
    parts.find_again = false;
    parts.top = parts.layout->row_of(parts.top_place);
}

void follow(Parts& parts, int at, int removed, int added) {
    if (at < parts.top_place) {
        parts.top_place = at + removed <= parts.top_place ? parts.top_place + added - removed : at;
    }
    parts.find_again = true;
}

int place_of_top(const Parts& parts) {
    return parts.text->state().line_start(parts.top.line) +
           parts.layout->line(parts.top.line)->row_start(parts.top.row);
}

// How many rows are wholly in view.
int whole_rows(const Parts& parts) {
    return std::max(1, static_cast<int>(std::floor(page_of(parts) / parts.height)));
}

std::int64_t rows_above(Parts& parts, TextLayout::Row row) {
    return parts.layout->rows_above(row.line) + row.row;
}

double value_of(Parts& parts) {
    return static_cast<double>(rows_above(parts, parts.top)) * parts.height + parts.rest;
}

// Goes so far down, or up when below 0, row by row: what is guessed is put right on the way.
void walk(Parts& parts, double distance) {
    const double to = parts.rest + distance;
    const auto rows = static_cast<int>(std::floor(to / parts.height));
    const TextLayout::Row from = parts.top;
    parts.top = parts.layout->moved(from, rows);
    const bool all = rows_above(parts, parts.top) - rows_above(parts, from) == rows;
    parts.rest = all ? to - rows * parts.height : 0; // 0 at the text's ends
}

// Measures what will be in view, and sees that no room is left below the last row.
void settle(Parts& parts) {
    if (parts.find_again) {
        find_top(parts);
    }
    parts.top = parts.layout->moved(parts.top, 0); // its line may have fewer rows now
    const int whole = whole_rows(parts);
    const TextLayout::Row below = parts.layout->moved(parts.top, whole);
    if (rows_above(parts, below) - rows_above(parts, parts.top) < whole) {
        parts.top = parts.layout->moved(below, 1 - whole);
        parts.rest = 0;
    }
    parts.top_place = place_of_top(parts);
}

void tell_adjustments(Parts& parts) {
    parts.telling = true;
    const double page = page_of(parts);
    // At the end the last row stands below whole ones too.
    const auto most =
        static_cast<double>(std::max<std::int64_t>(0, parts.layout->rows() - whole_rows(parts)));
    if (parts.down) {
        gtk_adjustment_configure(parts.down.get(), value_of(parts), 0, most * parts.height + page,
                                 parts.height, page * 0.9, page);
    }
    if (parts.across) {
        const double width = std::max(1, gtk_widget_get_width(parts.view));
        const double widest = parts.wrap ? 0 : parts.layout->widest() + 2 * kEdge;
        const double upper = std::max(width, widest);
        const double value =
            std::clamp(gtk_adjustment_get_value(parts.across.get()), 0.0, upper - width);
        gtk_adjustment_configure(parts.across.get(), value, 0, upper, width * 0.1, width * 0.9,
                                 width);
    }
    parts.telling = false;
}

void down_changed(GtkAdjustment* down, gpointer view) {
    Parts& parts = parts_of(view);
    if (parts.telling) {
        return;
    }
    if (parts.find_again) {
        find_top(parts);
    }
    const double value = gtk_adjustment_get_value(down);
    const double distance = value - value_of(parts);
    if (std::abs(distance) <= kFar * page_of(parts)) {
        walk(parts, distance);
    } else {
        const double row = std::floor(value / parts.height);
        parts.top = parts.layout->at(static_cast<std::int64_t>(row));
        parts.rest = value - row * parts.height;
    }
    parts.top_place = place_of_top(parts);
    gtk_widget_queue_allocate(parts.view); // which measures, tells how far it is now, and draws
}

void across_changed(GtkAdjustment*, gpointer view) {
    if (!parts_of(view).telling) {
        gtk_widget_queue_draw(GTK_WIDGET(view));
    }
}

void take_adjustment(Parts& parts, ObjectPtr<GtkAdjustment>& mine, gulong& handler,
                     GtkAdjustment* next, GCallback changed) {
    if (mine) {
        g_signal_handler_disconnect(mine.get(), handler);
    }
    mine = next != nullptr
               ? ObjectPtr<GtkAdjustment>::ref(next)
               : ObjectPtr<GtkAdjustment>::adopt_floating(gtk_adjustment_new(0, 0, 0, 0, 0, 0));
    handler = g_signal_connect(mine.get(), "value-changed", changed, parts.view);
    gtk_widget_queue_allocate(parts.view);
}

void drop_adjustment(ObjectPtr<GtkAdjustment>& mine, gulong handler) {
    if (mine) {
        g_signal_handler_disconnect(mine.get(), handler);
        mine = {};
    }
}

void paint_selected(Parts& parts, GtkSnapshot* snapshot, const LineLayout& line,
                    TextLayout::Row row, double left, double y, const GdkRGBA& colour) {
    const vermilion::TextSelection selection = parts.text->selection();
    if (selection.empty()) {
        return;
    }
    const int start = parts.text->state().line_start(row.line);
    GdkRGBA shade = colour;
    shade.alpha *= 0.25F;
    for (const LineLayout::Stretch& covered :
         line.stretches(row.row, selection.start() - start, selection.end() - start)) {
        const graphene_rect_t area =
            GRAPHENE_RECT_INIT(static_cast<float>(left + covered.x), static_cast<float>(y),
                               static_cast<float>(covered.width), static_cast<float>(parts.height));
        gtk_snapshot_append_color(snapshot, &shade, &area);
    }
}

void snapshot(GtkWidget* view, GtkSnapshot* snapshot) {
    Parts& parts = parts_of(view);
    const double page = page_of(parts);
    const double left =
        kEdge - (parts.across ? std::round(gtk_adjustment_get_value(parts.across.get())) : 0);
    const graphene_rect_t whole = GRAPHENE_RECT_INIT(
        0, 0, static_cast<float>(gtk_widget_get_width(view)), static_cast<float>(page));
    GdkRGBA colour;
    gtk_widget_get_color(view, &colour);
    parts.painter.begin(view, colour);
    gtk_snapshot_push_clip(snapshot, &whole);
    TextLayout::Row row = parts.top;
    for (double y = 0; y < page; y += parts.height) {
        const std::shared_ptr<const LineLayout> line = parts.layout->line(row.line);
        paint_selected(parts, snapshot, *line, row, left, y, colour);
        parts.painter.row(snapshot, parts.text->state(), parts.text->line_start(row.line), line,
                          row.row, left, y, parts.baseline, gtk_widget_get_width(view));
        const TextLayout::Row next = parts.layout->moved(row, 1);
        if (next.line == row.line && next.row == row.row) {
            break;
        }
        row = next;
    }
    gtk_snapshot_pop(snapshot);
    parts.painter.end();
}

void size_allocate(GtkWidget* view, int, int, int) {
    Parts& parts = parts_of(view);
    LineRoom room = parts.layout->room();
    room.width = std::max(0.0, gtk_widget_get_width(view) - 2 * kEdge);
    if (room.width != parts.layout->room().width) {
        parts.layout->set_room(room);
        find_top(parts);
    }
    settle(parts);
    tell_adjustments(parts);
}

void measure(GtkWidget*, GtkOrientation, int, int* minimum, int* natural, int* minimum_baseline,
             int* natural_baseline) {
    *minimum = 1;
    *natural = 100; // it is for a scrolled window, which gives it what there is
    *minimum_baseline = -1;
    *natural_baseline = -1;
}

// The font, or another thing that widths depend on.
void look_again(GtkWidget* view) {
    Parts& parts = parts_of(view);
    parts.layout->set_room(room_of(parts));
    parts.layout->measure_again();
    parts.find_again = true; // the top row begins elsewhere in its line
    gtk_widget_queue_allocate(view);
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
        take_adjustment(parts, parts.across, parts.across_changed,
                        GTK_ADJUSTMENT(g_value_get_object(value)), G_CALLBACK(across_changed));
        break;
    case kDown:
        take_adjustment(parts, parts.down, parts.down_changed,
                        GTK_ADJUSTMENT(g_value_get_object(value)), G_CALLBACK(down_changed));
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
        g_value_set_object(value, parts.across.get());
        break;
    case kDown:
        g_value_set_object(value, parts.down.get());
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
    drop_adjustment(parts.across, parts.across_changed);
    drop_adjustment(parts.down, parts.down_changed);
    parts.changing.reset();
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
}

static void vermilion_own_view_init(VermilionOwnView* self) {
    self->parts = new Parts(GTK_WIDGET(self));
    gtk_widget_set_focusable(GTK_WIDGET(self), TRUE);
}

namespace vermilion::ui {

GtkWidget* own_view_new(OwnText& text) {
    auto* view = GTK_WIDGET(g_object_new(VERMILION_TYPE_OWN_VIEW, nullptr));
    Parts* parts = VERMILION_OWN_VIEW(view)->parts;
    parts->text = &text;
    parts->layout =
        std::make_unique<TextLayout>(text, room_of(*parts), [view](std::string_view line, int) {
            return pango_measure(gtk_widget_get_pango_context(view), line, nullptr);
        });
    parts->changing = text.listen(
        [parts](int at, int removed, int added) { follow(*parts, at, removed, added); });
    parts->edited = text.listen_after([view] { gtk_widget_queue_allocate(view); });
    parts->selected = text.listen_selection([view] { gtk_widget_queue_draw(view); });
    return view;
}

bool is_own_view(GtkWidget* widget) {
    return widget != nullptr && VERMILION_IS_OWN_VIEW(widget);
}

void own_view_set_wrap(GtkWidget* view, bool wrap) {
    Parts& parts = parts_of(view);
    parts.wrap = wrap;
    parts.layout->set_room(room_of(parts));
    parts.find_again = true;
    gtk_widget_queue_allocate(view);
}

void own_view_set_tab_width(GtkWidget* view, int blanks) {
    Parts& parts = parts_of(view);
    parts.tab_blanks = std::max(1, blanks);
    parts.layout->set_room(room_of(parts));
    parts.find_again = true;
    gtk_widget_queue_allocate(view);
}

TextLayout& own_view_layout(GtkWidget* view) {
    return *parts_of(view).layout;
}

double own_view_row_height(GtkWidget* view) {
    return parts_of(view).height;
}

TextLayout::Row own_view_top(GtkWidget* view) {
    return parts_of(view).top;
}

} // namespace vermilion::ui
