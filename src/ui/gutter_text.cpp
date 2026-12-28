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

} // namespace vermilion::ui
