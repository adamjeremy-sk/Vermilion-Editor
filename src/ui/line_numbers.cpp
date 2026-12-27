// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Draws the numbers of the lines, and what a click on one selects.

#include "ui/line_numbers.h"

#include <algorithm>
#include <utility>

#include "ui/editor_scheme.h"

namespace vermilion::ui {

namespace {

constexpr int kLinePad = 6; // at both sides of a line's number

GtkTextIter end_of_line(const GtkTextIter& start) {
    GtkTextIter end = start;
    if (gtk_text_iter_ends_line(&end) == FALSE) {
        gtk_text_iter_forward_to_line_end(&end);
    }
    return end;
}

// The selection reaches from its far end over the whole of the clicked line.
void reach_to(GtkTextBuffer* buffer, const GtkTextIter& line) {
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_selection_bounds(buffer, &start, &end);
    const GtkTextIter line_end = end_of_line(line);
    if (gtk_text_iter_compare(&start, &line) < 0) {
        gtk_text_buffer_select_range(buffer, &start, &line_end);
    } else if (gtk_text_iter_compare(&end, &line_end) < 0) {
        gtk_text_buffer_select_range(buffer, &line_end, &line);
    } else {
        gtk_text_buffer_select_range(buffer, &end, &line);
    }
}

} // namespace

int text_width(GtkTextView* view, const std::string& text, int* height) {
    const auto layout = gtkx::ObjectPtr<PangoLayout>::adopt(
        gtk_widget_create_pango_layout(GTK_WIDGET(view), text.c_str()));
    int width = 0;
    pango_layout_get_pixel_size(layout.get(), &width, height);
    return width;
}

void NumberColumn::set_look(const StyleScheme& scheme) {
    constexpr const char* kStyle = "current-line-number";
    constexpr GdkRGBA kNone{0.0F, 0.0F, 0.0F, -1.0F};
    const TextStyle* style = scheme.find(kStyle);
    const GdkRGBA colour = scheme_colour(&scheme, kStyle, &TextStyle::foreground, kNone);
    cursor_colour_ = colour.alpha < 0.0F ? std::nullopt : std::optional<GdkRGBA>(colour);
    cursor_bold_ = style == nullptr || style->bold.value_or(true);
}

bool NumberColumn::make_room(const std::string& number) {
    const int width = text_width(view_, number) + 2 * pad_;
    return std::exchange(width_, width) != width;
}

void NumberColumn::begin(GtkWidget* gutter) {
    gtk_widget_get_color(gutter, &colour_);
    gutter_ = gutter;
    const guint serial = pango_context_get_serial(gtk_widget_get_pango_context(gutter));
    if (serial != font_serial_ || kept_.size() > kMostKept) {
        kept_.clear();
        font_serial_ = serial;
    }
    selected_ = gtk_text_buffer_get_has_selection(gtk_text_view_get_buffer(view_)) != FALSE;
}

const NumberColumn::Drawn& NumberColumn::drawn(std::uint32_t number, bool bold) {
    Drawn& one = kept_[{number, bold}];
    if (!one.layout) {
        one.layout = gtkx::ObjectPtr<PangoLayout>::adopt(
            gtk_widget_create_pango_layout(gutter_, std::to_string(number).c_str()));
        if (bold) {
            PangoAttrList* attributes = pango_attr_list_new();
            pango_attr_list_insert(attributes, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
            pango_layout_set_attributes(one.layout.get(), attributes);
            pango_attr_list_unref(attributes);
        }
        pango_layout_get_pixel_size(one.layout.get(), &one.width, &one.height);
    }
    return one;
}

void NumberColumn::draw(GtkSnapshot* snapshot, const GutterLine& line) {
    const std::uint32_t number = number_of(line.number);
    if (line.height <= 0 || number == 0) {
        return;
    }
    const Drawn& one = drawn(number, line.cursor && cursor_bold_ && !selected_);
    const auto left = static_cast<float>(std::max(width_ - pad_ - one.width, pad_));
    const float top = static_cast<float>(line.top) +
                      static_cast<float>(std::max(line.first_height - one.height, 0)) * 0.5F;
    const GdkRGBA& colour = line.cursor && cursor_colour_.has_value() ? *cursor_colour_ : colour_;
    gtk_snapshot_save(snapshot);
    const graphene_point_t at = GRAPHENE_POINT_INIT(left, top);
    gtk_snapshot_translate(snapshot, &at);
    gtk_snapshot_append_layout(snapshot, one.layout.get(), &colour);
    gtk_snapshot_restore(snapshot);
}

LineNumbers::LineNumbers(GtkTextView* view) : NumberColumn(view, kLinePad) {}

// Room for two digits at least, so that the text does not move at line 10.
std::string LineNumbers::widest() const {
    return std::to_string(
        std::max(gtk_text_buffer_get_line_count(gtk_text_view_get_buffer(view())), 99));
}

bool LineNumbers::outgrown() const {
    return widest().size() != digits_;
}

bool LineNumbers::measure() {
    const std::string number = widest();
    digits_ = number.size();
    return make_room(number);
}

void LineNumbers::clicked(const GtkTextIter& line, int presses, GdkModifierType keys) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view()); // borrowed
    if (presses == 2 || (presses == 1 && (keys & GDK_CONTROL_MASK) != 0)) {
        const GtkTextIter end = end_of_line(line);
        gtk_text_buffer_select_range(buffer, &end, &line);
    } else if (presses == 1 && (keys & GDK_SHIFT_MASK) != 0) {
        reach_to(buffer, line);
    } else if (presses == 1) {
        gtk_text_buffer_place_cursor(buffer, &line);
    }
}

} // namespace vermilion::ui
