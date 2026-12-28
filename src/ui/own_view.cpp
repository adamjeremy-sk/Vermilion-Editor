// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Measures with Pango, and paints from the row at the top down.

#include "ui/own_view.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include "gtkx/object_ptr.h"
#include "ui/own_view_accessible.h"
#include "ui/own_view_input.h"
#include "ui/pango_measure.h"
#include "ui/row_scroll.h"
#include "ui/selection_look.h"
#include "ui/view_clipboard.h"
#include "ui/view_cursor.h"
#include "ui/view_drag.h"
#include "ui/view_painter.h"
#include "ui/view_typing.h"

namespace {

using vermilion::LineRoom;
using vermilion::OwnText;
using vermilion::TextLayout;
using vermilion::gtkx::ObjectPtr;
using vermilion::ui::OwnViewLooks;
using vermilion::ui::RowScroll;

constexpr double kEdge = RowScroll::kEdge;

struct Parts {
    explicit Parts(GtkWidget* widget)
        : view(widget), scroll(widget), selection(widget), cursor(widget) {}

    GtkWidget* view;
    // These are there once own_view_new() is done; GTK sets the adjustments before.
    OwnText* text = nullptr;
    std::unique_ptr<TextLayout> layout;
    std::unique_ptr<vermilion::CursorMoves> moves;
    std::unique_ptr<vermilion::EditedText::Listener> edited;
    std::unique_ptr<vermilion::EditedText::Listener> selected;

    RowScroll scroll;
    GtkWidget* gutter = nullptr; // a child of the view
    vermilion::ui::ViewPainter painter;
    vermilion::ui::SelectionLook selection;
    vermilion::ui::ViewCursor cursor;
    std::unique_ptr<vermilion::ui::ViewTyping> typing;
    std::unique_ptr<vermilion::ui::ViewClipboard> clipboard;
    std::unique_ptr<vermilion::ui::ViewDrag> drag;

    bool wrap = true;
    int tab_blanks = 4;
    double height = 1;   // of a row
    double baseline = 0; // from the top of a row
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

static void accessible_text(GtkAccessibleTextInterface* functions) {
    vermilion::ui::own_view_accessible_text(functions);
}

G_DEFINE_FINAL_TYPE_WITH_CODE(VermilionOwnView, vermilion_own_view, GTK_TYPE_WIDGET,
                              G_IMPLEMENT_INTERFACE(GTK_TYPE_SCROLLABLE, nullptr)
                                  G_IMPLEMENT_INTERFACE(GTK_TYPE_ACCESSIBLE_TEXT, accessible_text))

namespace {

enum Property { kAcross = 1, kDown, kAcrossPolicy, kDownPolicy };

Parts& parts_of(gpointer view) {
    return *VERMILION_OWN_VIEW(view)->parts;
}

// The height and the baseline of every row, and the width of a tab: what the font says. A letter of
// another font can be taller; it then reaches into the row beside it, and all rows stay the same.
LineRoom room_of(Parts& parts) {
    const auto sample =
        ObjectPtr<PangoLayout>::adopt(gtk_widget_create_pango_layout(parts.view, "Ag"));
    parts.height = vermilion::ui::own_view_row_height_in(gtk_widget_get_pango_context(parts.view));
    parts.scroll.set_row_height(parts.height);
    parts.baseline = pango_layout_get_baseline(sample.get()) / static_cast<double>(PANGO_SCALE);
    pango_layout_set_text(sample.get(), " ", 1);
    int blank = 0;
    pango_layout_get_size(sample.get(), &blank, nullptr);
    LineRoom room;
    room.width = parts.scroll.room();
    room.tab = std::max(1.0, parts.tab_blanks * blank / static_cast<double>(PANGO_SCALE));
    room.wrap = parts.wrap;
    return room;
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
    parts.layout->set_room(room_of(parts));
    parts.layout->measure_again();
    parts.scroll.rows_changed();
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
    self->parts = new Parts(GTK_WIDGET(self));
    gtk_widget_set_focusable(GTK_WIDGET(self), TRUE);
}

namespace vermilion::ui {

GtkWidget* own_view_new(OwnText& text) {
    auto* view = GTK_WIDGET(g_object_new(VERMILION_TYPE_OWN_VIEW, nullptr));
    Parts* parts = VERMILION_OWN_VIEW(view)->parts;
    parts->text = &text;
    parts->layout =
        std::make_unique<TextLayout>(text, room_of(*parts), [parts](std::string_view line, int at) {
            PangoAttrList* looks =
                at >= 0 ? parts->painter.letters(*parts->text, *parts->layout, at) : nullptr;
            MeasuredLine measured =
                pango_measure(gtk_widget_get_pango_context(parts->view), line, looks, parts->wrap);
            g_clear_pointer(&looks, pango_attr_list_unref);
            return measured;
        });
    parts->moves = std::make_unique<CursorMoves>(text, *parts->layout);
    parts->scroll.set_text(text, *parts->layout);
    parts->typing = std::make_unique<ViewTyping>(view, text);
    parts->clipboard = std::make_unique<ViewClipboard>(view, text);
    parts->drag = std::make_unique<ViewDrag>(view, text);
    parts->edited = text.listen_after([parts] {
        parts->typing->text_moved();
        gtk_widget_queue_allocate(parts->view);
    });
    parts->selected = text.listen_selection([parts] {
        parts->typing->text_moved();
        gtk_widget_queue_draw(parts->view);
        if (parts->gutter != nullptr) {
            gtk_widget_queue_draw(parts->gutter);
        }
    });
    add_own_view_input(view, text);
    add_own_view_accessible(view, text);
    return view;
}

int own_view_row_height_in(PangoContext* context) {
    const auto sample = gtkx::ObjectPtr<PangoLayout>::adopt(pango_layout_new(context));
    pango_layout_set_text(sample.get(), "Ag", -1);
    int height = 0;
    pango_layout_get_size(sample.get(), nullptr, &height);
    return std::max(1, static_cast<int>(std::lround(height / static_cast<double>(PANGO_SCALE))));
}

bool is_own_view(GtkWidget* widget) {
    return widget != nullptr && VERMILION_IS_OWN_VIEW(widget);
}

void own_view_set_wrap(GtkWidget* view, bool wrap) {
    Parts& parts = parts_of(view);
    parts.wrap = wrap;
    parts.layout->set_room(room_of(parts));
    parts.scroll.rows_changed();
}

void own_view_set_tab_width(GtkWidget* view, int blanks) {
    Parts& parts = parts_of(view);
    parts.tab_blanks = std::max(1, blanks);
    parts.layout->set_room(room_of(parts));
    parts.scroll.rows_changed();
}

void own_view_set_columns(GtkWidget* view, std::vector<GutterColumn*> columns,
                          std::function<const GdkRGBA*()> line_colour) {
    Parts& parts = parts_of(view);
    g_clear_pointer(&parts.gutter, gtk_widget_unparent);
    if (!columns.empty()) {
        parts.gutter = text_gutter_new(gutter_text_of(view, *parts.text), std::move(columns),
                                       std::move(line_colour));
        gtk_widget_set_cursor_from_name(parts.gutter, "default");
        gtk_widget_set_parent(parts.gutter, view);
    }
    gtk_widget_queue_allocate(view);
}

GtkWidget* own_view_gutter(GtkWidget* view) {
    return parts_of(view).gutter;
}

ViewCursor& own_view_cursor(GtkWidget* view) {
    return parts_of(view).cursor;
}

ViewTyping& own_view_typing(GtkWidget* view) {
    return *parts_of(view).typing;
}

ViewClipboard& own_view_clipboard(GtkWidget* view) {
    return *parts_of(view).clipboard;
}

ViewDrag& own_view_drag(GtkWidget* view) {
    return *parts_of(view).drag;
}

void own_view_set_editable(GtkWidget* view, bool on) {
    ViewTyping& typing = own_view_typing(view);
    typing.set_editable(on);
    own_view_ask_first(view, on ? typing.input_method() : nullptr);
}

void own_view_show_unfinished(GtkWidget* view, int at, std::string letters, PangoAttrList* looks) {
    Parts& parts = parts_of(view);
    parts.painter.set_unfinished_looks(looks);
    parts.layout->set_unfinished(at, std::move(letters));
    parts.scroll.rows_changed();
}

int own_view_tab_width(GtkWidget* view) {
    return parts_of(view).tab_blanks;
}

TextLayout& own_view_layout(GtkWidget* view) {
    return *parts_of(view).layout;
}

double own_view_row_height(GtkWidget* view) {
    return parts_of(view).height;
}

CursorMoves& own_view_moves(GtkWidget* view) {
    return *parts_of(view).moves;
}

RowScroll& own_view_scroll(GtkWidget* view) {
    return parts_of(view).scroll;
}

void own_view_show_cursor(GtkWidget* view) {
    Parts& parts = parts_of(view);
    const vermilion::TextSelection selection = parts.text->selection();
    constexpr int kMargin = 3; // rows: a match has some of what is around it
    parts.scroll.bring_into_view(selection.cursor, kMargin);
    if (parts.text->line_of(selection.start()) == parts.text->line_of(selection.end())) {
        parts.scroll.bring_across(selection.start(), selection.end());
    }
}

void own_view_set_looks(GtkWidget* view, OwnViewLooks looks) {
    Parts& parts = parts_of(view);
    parts.painter.set_looks(std::move(looks));
    own_view_look_again(view, 0, parts.layout->lines());
}

// A line that is measured again is another one for the painter too.
void own_view_look_again(GtkWidget* view, int first, int last) {
    parts_of(view).layout->measure_again(first, last);
    gtk_widget_queue_allocate(view);
}

TextLayout::Row own_view_row_at(GtkWidget* view, double y) {
    Parts& parts = parts_of(view);
    const double row = std::floor(std::clamp(y / parts.height, -10000.0, 10000.0));
    return parts.layout->moved(parts.scroll.top(), static_cast<int>(row));
}

int own_view_line_at(GtkWidget* view, double y) {
    return gutter_text_of(view, *parts_of(view).text)->line_at(y);
}

int own_view_place_at(GtkWidget* view, double x, double y) {
    Parts& parts = parts_of(view);
    return parts.layout->place_at(own_view_row_at(view, y), x - parts.scroll.left());
}

} // namespace vermilion::ui
