// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Row by row from the top: the line's ground, the marks, the letters, and over them once more the
// part that is selected.

#include "ui/view_painter.h"

#include <algorithm>
#include <cmath>

namespace vermilion::ui {

namespace {

constexpr double kDot = 2; // the side of a square, in pixels
constexpr double kDotPeriod = 4;

graphene_rect_t area_of(double x, double y, double width, double height) {
    return GRAPHENE_RECT_INIT(static_cast<float>(x), static_cast<float>(y),
                              static_cast<float>(width), static_cast<float>(height));
}

void fill(GtkSnapshot* snapshot, const GdkRGBA& colour, double x, double y, double width,
          double height) {
    const graphene_rect_t area = area_of(x, y, width, height);
    gtk_snapshot_append_color(snapshot, &colour, &area);
}

} // namespace

void ViewPainter::forget() {
    painter_.forget();
    selected_painter_.forget();
}

void ViewPainter::set_unfinished_looks(PangoAttrList* looks) {
    unfinished_looks_ = {looks != nullptr ? pango_attr_list_ref(looks) : nullptr,
                         pango_attr_list_unref};
}

PangoAttrList* ViewPainter::letters(const OwnText& text, TextLayout& layout, int line) const {
    PangoAttrList* list = looks_.letters ? looks_.letters(line) : nullptr;
    const TextLayout::Unfinished& unfinished = layout.unfinished();
    if (unfinished.characters == 0 || unfinished.line != line) {
        return list;
    }
    PangoAttrList* all = list != nullptr ? pango_attr_list_copy(list) : pango_attr_list_new();
    g_clear_pointer(&list, pango_attr_list_unref);
    const std::size_t before = text.piece(text.line_start(line), unfinished.at).size();
    const auto at = static_cast<int>(before);
    const auto bytes = static_cast<int>(unfinished.letters.size());
    if (unfinished_looks_ != nullptr) {
        pango_attr_list_splice(all, unfinished_looks_.get(), at, bytes);
    } else {
        pango_attr_list_update(all, at, 0, bytes);
    }
    return all;
}

// Without their colours where they are selected: bold ones stay as wide as they are.
PangoAttrList* ViewPainter::letters_of(int line, bool coloured) const {
    PangoAttrList* list = letters(*text_, *layout_, line);
    if (list == nullptr || coloured) {
        return list;
    }
    PangoAttrList* plain = pango_attr_list_copy(list); // it may be shared with others
    pango_attr_list_unref(list);
    PangoAttrList* colours = pango_attr_list_filter(
        plain,
        [](PangoAttribute* one, gpointer) -> gboolean {
            return one->klass->type == PANGO_ATTR_FOREGROUND;
        },
        nullptr);
    g_clear_pointer(&colours, pango_attr_list_unref);
    return plain;
}

// A place of the text among the letters that are shown.
int ViewPainter::shown(int place) const {
    return place > unfinished_at_ ? place + unfinished_ : place;
}

void ViewPainter::paint_ground(GtkSnapshot* snapshot, const LineLayout& line, TextLayout::Row row,
                               double left, double y) {
    if (const GdkRGBA* ground = looks_.ground ? looks_.ground(row.line) : nullptr) {
        fill(snapshot, *ground, 0, y, width_, height_);
    }
    gather(looks_.marks, line, row, left);
    for (const OwnViewMark& mark : marks_) {
        for (const LineLayout::Stretch& covered : line.stretches(row.row, mark.from, mark.to)) {
            fill(snapshot, mark.colour, left + covered.x, y, covered.width, height_);
        }
    }
}

int ViewPainter::own(int place) const {
    return place <= unfinished_at_ ? place : std::max(unfinished_at_, place - unfinished_);
}

void ViewPainter::gather(const Ask& ask, const LineLayout& line, TextLayout::Row row, double left) {
    marks_.clear();
    if (!ask) {
        return;
    }
    int from = line.row_end(row.row);
    int to = line.row_start(row.row);
    for (const LineLayout::Piece& piece : line.pieces(row.row, -left, width_ - left)) {
        from = std::min(from, piece.from);
        to = std::max(to, piece.to);
    }
    if (from >= to) {
        return;
    }
    const int start = text_->line_start(row.line);
    const int shown_start = shown_.line_start(row.line);
    ask(row.line, own(shown_start + from) - start, own(shown_start + to) - start, marks_);
    for (OwnViewMark& mark : marks_) {
        mark.from = shown(start + mark.from) - shown_start;
        mark.to = shown(start + mark.to) - shown_start;
    }
}

// Squares, one after the other. Whole ones are left out at the left, so that they stand still while
// the text moves sideways.
void ViewPainter::paint_dots(GtkSnapshot* snapshot, const LineLayout& line, TextLayout::Row row,
                             double left, double y) {
    gather(looks_.dots, line, row, left);
    for (const OwnViewMark& mark : marks_) {
        for (const LineLayout::Stretch& covered : line.stretches(row.row, mark.from, mark.to)) {
            const double x = std::round(left + covered.x);
            const double from = x + std::floor(std::max(0.0, -x) / kDotPeriod) * kDotPeriod;
            const double to = std::min(x + covered.width, static_cast<double>(width_));
            if (to <= from) {
                continue;
            }
            const double top = y + height_ - kDot;
            const graphene_rect_t all = area_of(from, top, to - from, kDot);
            const graphene_rect_t one = area_of(from, top, kDotPeriod, kDot);
            gtk_snapshot_push_repeat(snapshot, &all, &one);
            fill(snapshot, mark.colour, from, top, kDot, kDot);
            gtk_snapshot_pop(snapshot);
        }
    }
}

// What the selection covers of a row. Where it goes on into the next row, all behind the text is
// selected too: so a line without letters is seen to be.
std::vector<LineLayout::Stretch> ViewPainter::selected_in(const TextSelection& selection, int start,
                                                          const LineLayout& line, int row,
                                                          double left) const {
    const int from = selection.start() - start;
    const int to = selection.end() - start;
    std::vector<LineLayout::Stretch> covered;
    if (selection.empty() || to <= line.row_start(row) || from > line.row_end(row)) {
        return covered;
    }
    for (const LineLayout::Stretch& one : line.stretches(row, from, to)) {
        covered.push_back({left + one.x, one.width});
    }
    const bool last = row + 1 == line.rows();
    if (last ? to > line.row_end(row) : from < line.row_end(row) && to >= line.row_end(row)) {
        const double begin = line.right_to_left() ? 0 : left + line.right(row);
        const double end = line.right_to_left() ? left + line.left(row) : width_;
        if (end > begin) {
            covered.push_back({begin, end - begin});
        }
    }
    return covered;
}

void ViewPainter::paint_selected(GtkSnapshot* snapshot,
                                 const std::shared_ptr<const LineLayout>& line, TextLayout::Row row,
                                 double left, double y) {
    const int start = shown_.line_start(row.line);
    for (const LineLayout::Stretch& covered :
         selected_in(selection_, start, *line, row.row, left)) {
        if (!selected_.letters.has_value()) {
            GdkRGBA shade = colour_;
            shade.alpha *= 0.25F;
            fill(snapshot, selected_.ground.value_or(shade), covered.x, y, covered.width, height_);
            continue;
        }
        // The letters once more, over what was there; one that is cut has both colours.
        const graphene_rect_t area = area_of(covered.x, y, covered.width, height_);
        gtk_snapshot_push_clip(snapshot, &area);
        fill(snapshot, selected_.ground.value_or(colour_), covered.x, y, covered.width, height_);
        selected_painter_.row(snapshot, shown_, start, line, row.row, left, y, baseline_, width_,
                              [this, &row] { return letters_of(row.line, false); });
        gtk_snapshot_pop(snapshot);
    }
}

void ViewPainter::paint(GtkWidget* view, GtkSnapshot* snapshot, const OwnText& text,
                        TextLayout& layout, const Place& place, const Selected& selected) {
    height_ = place.height;
    baseline_ = place.baseline;
    width_ = gtk_widget_get_width(view);
    gtk_widget_get_color(view, &colour_);
    selected_ = selected;
    text_ = &text;
    layout_ = &layout;
    const TextLayout::Unfinished& unfinished = layout.unfinished();
    unfinished_at_ = unfinished.at;
    unfinished_ = unfinished.characters;
    shown_ = unfinished_ > 0
                 ? text.state().replaced(unfinished.at, unfinished.at, unfinished.letters)
                 : text.state();
    selection_ = {shown(text.selection().anchor), shown(text.selection().cursor)};
    painter_.begin(view, colour_);
    selected_painter_.begin(view, selected_.letters.value_or(colour_));
    const int bottom = gtk_widget_get_height(view);
    TextLayout::Row row = place.top;
    for (double y = 0; y < bottom; y += height_) {
        if (layout.hidden(row.line)) { // all lines are folded away
            break;
        }
        const std::shared_ptr<const LineLayout> line = layout.line(row.line);
        paint_ground(snapshot, *line, row, place.left, y);
        // A ground without a colour of its own for the letters lies under them.
        if (!selected_.letters.has_value()) {
            paint_selected(snapshot, line, row, place.left, y);
        }
        painter_.row(snapshot, shown_, shown_.line_start(row.line), line, row.row, place.left, y,
                     baseline_, width_, [this, &row] { return letters_of(row.line, true); });
        if (selected_.letters.has_value()) {
            paint_selected(snapshot, line, row, place.left, y);
        }
        paint_dots(snapshot, *line, row, place.left, y);
        const TextLayout::Row next = layout.moved(row, 1);
        if (next.line == row.line && next.row == row.row) {
            break;
        }
        row = next;
    }
    painter_.end();
    selected_painter_.end();
}

} // namespace vermilion::ui
