// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Asks a GtkTextView for the lines beside its gutter.

#include "ui/gutter_text.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

#include "ui/own_view.h"
#include "ui/row_scroll.h"

namespace vermilion::ui {

namespace {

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

class OfTextView : public GutterText {
public:
    OfTextView(GtkTextView* view, std::function<EditedText&()> text)
        : view_(view), text_(std::move(text)) {}

    GtkWidget* view() const override { return GTK_WIDGET(view_); }
    EditedText& text() const override { return text_(); }
    int margin() const override { return gtk_text_view_get_left_margin(view_); }
    std::vector<GutterLine> lines_in_view() const override;
    int line_at(double y) const override;

private:
    GtkTextView* view_;
    std::function<EditedText&()> text_;
};

// GTK gives hidden lines no height, all at one place.
std::vector<GutterLine> OfTextView::lines_in_view() const {
    GdkRectangle visible;
    gtk_text_view_get_visible_rect(view_, &visible);
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(view_); // borrowed
    GtkTextIter cursor;
    gtk_text_buffer_get_iter_at_mark(buffer, &cursor, gtk_text_buffer_get_insert(buffer));
    const int cursor_line = gtk_text_iter_get_line(&cursor);
    std::vector<GutterLine> lines;
    int y = visible.y;
    const int bottom = visible.y + visible.height;
    while (y < bottom || lines.empty()) {
        GtkTextIter at;
        gtk_text_view_get_line_at_y(view_, &at, y, nullptr);
        GutterLine line;
        int top = 0;
        gtk_text_view_get_line_yrange(view_, &at, &top, &line.height);
        line.number = gtk_text_iter_get_line(&at);
        if (line.height <= 0 || top + line.height <= y) {
            break; // behind the last line
        }
        line.top = top - visible.y;
        line.first_height = first_row_height(view_, at, top, line.height);
        line.cursor = line.number == cursor_line;
        lines.push_back(line);
        y = top + line.height;
    }
    return lines;
}

int OfTextView::line_at(double y) const {
    GdkRectangle visible;
    gtk_text_view_get_visible_rect(view_, &visible);
    const int place = visible.y + static_cast<int>(y);
    GtkTextIter line;
    gtk_text_view_get_line_at_y(view_, &line, place, nullptr);
    int top = 0;
    int height = 0;
    gtk_text_view_get_line_yrange(view_, &line, &top, &height);
    return place < top || place > top + height ? -1 : gtk_text_iter_get_line(&line);
}

class OfOwnView : public GutterText {
public:
    OfOwnView(GtkWidget* view, EditedText& text) : view_(view), text_(text) {}

    GtkWidget* view() const override { return view_; }
    EditedText& text() const override { return text_; }
    int margin() const override { return static_cast<int>(RowScroll::kEdge); }
    std::vector<GutterLine> lines_in_view() const override;
    int line_at(double y) const override;

private:
    GtkWidget* view_;
    EditedText& text_;
};

std::vector<GutterLine> OfOwnView::lines_in_view() const {
    TextLayout& layout = own_view_layout(view_);
    const int cursor_line = text_.line_of(text_.selection().cursor);
    const auto row_height = static_cast<int>(own_view_row_height(view_));
    const int view_height = gtk_widget_get_height(view_);
    std::vector<GutterLine> lines;
    TextLayout::Row row = own_view_scroll(view_).top();
    int top = -row.row * row_height; // the first line can begin above the view
    while (top < view_height) {
        GutterLine line;
        line.number = row.line;
        line.top = top;
        line.first_height = row_height;
        line.height = layout.line(row.line)->rows() * row_height;
        line.cursor = row.line == cursor_line;
        lines.push_back(line);
        top += line.height;
        const TextLayout::Row next = layout.moved({row.line, layout.line(row.line)->rows() - 1}, 1);
        if (next.line == row.line) {
            break;
        }
        row = next;
    }
    return lines;
}

// Also of one that is above or below the view.
int OfOwnView::line_at(double y) const {
    TextLayout& layout = own_view_layout(view_);
    const TextLayout::Row top = own_view_scroll(view_).top();
    const auto rows =
        static_cast<int>(std::floor(std::clamp(y / own_view_row_height(view_), -10000.0, 10000.0)));
    const TextLayout::Row there = layout.moved(top, rows);
    const std::int64_t gone =
        layout.rows_above(there.line) + there.row - layout.rows_above(top.line) - top.row;
    return gone == rows && !layout.hidden(there.line) ? there.line : -1;
}

} // namespace

std::unique_ptr<GutterText> gutter_text_of(GtkWidget* own_view, EditedText& text) {
    return std::make_unique<OfOwnView>(own_view, text);
}

std::unique_ptr<GutterText> gutter_text_of(GtkTextView* view, std::function<EditedText&()> text) {
    return std::make_unique<OfTextView>(view, std::move(text));
}

} // namespace vermilion::ui
