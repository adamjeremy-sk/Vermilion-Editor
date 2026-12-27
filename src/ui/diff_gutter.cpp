// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Fills the gutter of a diff pane.

#include "ui/diff_gutter.h"

#include <algorithm>
#include <string>
#include <utility>

#include "ui/code_view.h"
#include "ui/hidden_text.h"
#include "ui/line_numbers.h"

namespace vermilion::ui {

namespace {

// The gap at both sides of the numbers, in pixels.
constexpr int kNumberPad = 5;

constexpr const char* kIcons[3] = {"go-next-symbolic", "list-add-symbolic",
                                   "object-select-symbolic"};

std::string widest_number(std::size_t highest) {
    return std::string(std::max<std::size_t>(std::to_string(highest).size(), 2), '0');
}

} // namespace

DiffGutter::Numbers::Numbers(const DiffGutter& owner, GtkTextView* view)
    : NumberColumn(view, kNumberPad), owner_(owner) {}

DiffGutter::DiffGutter(GtkWidget* view) : view_(view), number_column_(*this, GTK_TEXT_VIEW(view)) {
    std::vector<GutterColumn*> all;
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        columns_[i] = std::make_unique<DiffChoiceColumn>(GTK_TEXT_VIEW(view_), kIcons[i]);
        columns_[i]->set_listener([this, i](std::size_t row) {
            const std::function<void(std::size_t, DiffChoice)> run = chosen_;
            if (run) {
                run(row, static_cast<DiffChoice>(i));
            }
        });
        all.push_back(columns_[i].get());
    }
    all.push_back(&number_column_);
    CodeView::of(view_).set_columns(std::move(all));
}

// The view may live on in a parent.
DiffGutter::~DiffGutter() {
    CodeView::of(view_).set_columns({});
}

std::vector<std::uint32_t> DiffGutter::numbers_of(const DiffLayout& layout, PaneSide side) {
    std::vector<std::uint32_t> numbers;
    numbers.reserve(layout.rows.size());
    for (const DiffRow& row : layout.rows) {
        const std::size_t line = side == PaneSide::Left ? row.left : row.right;
        numbers.push_back(line == kDiffNoLine ? 0 : static_cast<std::uint32_t>(line + 1));
    }
    return numbers;
}

void DiffGutter::set_numbers(std::vector<std::uint32_t> numbers) {
    numbers_ = std::move(numbers);
    highest_ = numbers_.empty() ? 0 : *std::max_element(numbers_.begin(), numbers_.end());
    measure();
    gtk_widget_queue_draw(CodeView::of(view_).gutter());
}

std::uint32_t DiffGutter::shown_number_at(int row) const {
    const std::uint32_t number = number_at(static_cast<std::size_t>(row));
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view_)); // borrowed
    if (number == 0 || row + 1 != gtk_text_buffer_get_line_count(buffer)) {
        return number;
    }
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_line(buffer, &at, row);
    if (gtk_text_iter_is_end(&at) != FALSE) {
        gtk_text_iter_backward_char(&at); // an empty line has no character that could be hidden
    }
    return is_hidden(at) ? 0 : number;
}

void DiffGutter::show_choices(const std::array<bool, 3>& columns, const ChoiceRows& rows, bool on) {
    for (std::size_t i = 0; i < columns_.size(); ++i) {
        columns_[i]->set_shown(columns[i]);
        columns_[i]->set_rows(rows[i], on);
    }
    text_gutter_measure(CodeView::of(view_).gutter());
}

void DiffGutter::set_listener(std::function<void(std::size_t, DiffChoice)> chosen) {
    chosen_ = std::move(chosen);
}

void DiffGutter::measure() {
    int height = 0;
    const std::string widest = widest_number(highest_);
    text_width(GTK_TEXT_VIEW(view_), widest, &height);
    number_column_.make_room_for(widest);
    for (const auto& column : columns_) {
        column->set_wide(height + 6);
    }
    text_gutter_measure(CodeView::of(view_).gutter());
}

int DiffGutter::width_for(std::size_t lines, int columns) const {
    int height = 0;
    const int width = text_width(GTK_TEXT_VIEW(view_), widest_number(lines), &height);
    return width + 2 * kNumberPad + columns * (height + 6);
}

} // namespace vermilion::ui
