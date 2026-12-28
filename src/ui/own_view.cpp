// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Makes the view of a text, and what others ask of it.

#include "ui/own_view.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gtkx/object_ptr.h"
#include "ui/own_view_accessible.h"
#include "ui/own_view_input.h"
#include "ui/own_view_parts.h"
#include "ui/pango_measure.h"

namespace vermilion::ui {

namespace {

using Parts = OwnViewParts;

Parts& parts_of(gpointer view) {
    return *VERMILION_OWN_VIEW(view)->parts;
}

} // namespace

LineRoom own_view_room(OwnViewParts& parts) {
    const auto sample =
        gtkx::ObjectPtr<PangoLayout>::adopt(gtk_widget_create_pango_layout(parts.view, "Ag"));
    parts.height = own_view_row_height_in(gtk_widget_get_pango_context(parts.view));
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

GtkWidget* own_view_new(OwnText& text) {
    auto* view = GTK_WIDGET(g_object_new(VERMILION_TYPE_OWN_VIEW, nullptr));
    Parts* parts = VERMILION_OWN_VIEW(view)->parts;
    parts->text = &text;
    parts->layout = std::make_unique<TextLayout>(
        text, own_view_room(*parts), [parts](std::string_view line, int at) {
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
    // The gutter shows the current line as long as the view has the keyboard.
    g_signal_connect(view, "notify::has-focus", G_CALLBACK(+[](GtkWidget* self, GParamSpec*) {
                         if (GtkWidget* gutter = parts_of(self).gutter) {
                             gtk_widget_queue_draw(gutter);
                         }
                     }),
                     nullptr);
    add_own_view_input(view, text);
    add_own_view_accessible(view, text);
    return view;
}

GtkWidget* own_view_new(std::shared_ptr<OwnText> text) {
    GtkWidget* view = own_view_new(*text);
    parts_of(view).kept = std::move(text);
    return view;
}

GdkRectangle own_view_rectangle_of(GtkWidget* view, int place) {
    Parts& parts = parts_of(view);
    const TextLayout::Row row = parts.layout->row_of(place);
    const TextLayout::Row top = parts.scroll.top();
    const auto rows = static_cast<double>(parts.layout->rows_above(row.line) + row.row -
                                          parts.layout->rows_above(top.line) - top.row);
    return {static_cast<int>(parts.scroll.left() + parts.layout->x_of(place)),
            static_cast<int>(rows * parts.height), 1, static_cast<int>(parts.height)};
}

void own_view_set_told(GtkWidget* view, std::function<void()> font) {
    parts_of(view).font_told = std::move(font);
}

void own_view_set_going(GtkWidget* view, std::function<void()> going) {
    parts_of(view).going = std::move(going);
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
    parts.layout->set_room(own_view_room(parts));
    parts.scroll.rows_changed();
}

void own_view_set_tab_width(GtkWidget* view, int blanks) {
    Parts& parts = parts_of(view);
    parts.tab_blanks = std::max(1, blanks);
    parts.layout->set_room(own_view_room(parts));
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

OwnText& own_view_text(GtkWidget* view) {
    return *parts_of(view).text;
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
