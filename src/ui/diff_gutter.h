// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The gutter of a diff pane: the numbers of its lines and, beside them, the buttons of the choices.

#pragma once

#include <gtk/gtk.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "core/diff_choice.h"
#include "core/diff_fill.h"
#include "core/diff_rows.h"
#include "ui/diff_choice_column.h"
#include "ui/line_numbers.h"
#include "ui/text_gutter.h"

namespace vermilion::ui {

// The rows of a pane that offer a choice, for each DiffChoice in its order.
using ChoiceRows = std::array<std::vector<std::size_t>, 3>;

// Lines are numbered as in the text of the pane's side, from 1; a filler and a marker row have no
// number. The buttons are at the first row of each change, and only when they are shown at all: a
// column stands for a choice, and Keep Mine's only while a place is open. Main loop only.
class DiffGutter {
public:
    // Into the gutter of `view`, a code view (borrowed: it must outlive this object).
    explicit DiffGutter(GtkWidget* view);
    ~DiffGutter();

    DiffGutter(const DiffGutter&) = delete;
    DiffGutter& operator=(const DiffGutter&) = delete;

    // The numbers of the rows of a layout on one side, 0 for none; and those of the rows shown.
    static std::vector<std::uint32_t> numbers_of(const DiffLayout& layout, PaneSide side);
    void set_numbers(std::vector<std::uint32_t> numbers);

    // The columns that are shown, and the rows of their buttons; `on` false: they take no clicks.
    void show_choices(const std::array<bool, 3>& columns, const ChoiceRows& rows, bool on);

    // `chosen` is called with the row and the choice of a button that is clicked.
    void set_listener(std::function<void(std::size_t, DiffChoice)> chosen);

    // The look of the numbers in a scheme.
    void set_look(const StyleScheme& scheme) { number_column_.set_look(scheme); }

    // Makes room for the numbers and the buttons in the view's font as it is now.
    void measure();

    // How wide the gutter would be for a text of `lines` lines, with `columns` columns of buttons.
    int width_for(std::size_t lines, int columns) const;

    // For the tests: a choice's column.
    const DiffChoiceColumn& column(DiffChoice choice) const {
        return *columns_[static_cast<std::size_t>(choice)];
    }
    // The number shown at `row`, 0 for none.
    std::uint32_t number_at(std::size_t row) const {
        return row < numbers_.size() ? numbers_[row] : 0;
    }
    // The number drawn beside it: GTK leaves an empty row for the text's last line when that is
    // folded away with the ones above it, and that row has none.
    std::uint32_t shown_number_at(int row) const;

private:
    class Numbers : public NumberColumn {
    public:
        Numbers(const DiffGutter& owner, GtkTextView* view);
        void make_room_for(const std::string& number) { make_room(number); }

    protected:
        std::uint32_t number_of(int line) const override { return owner_.shown_number_at(line); }

    private:
        const DiffGutter& owner_;
    };

    GtkWidget* view_; // borrowed
    std::array<std::unique_ptr<DiffChoiceColumn>, 3> columns_;
    Numbers number_column_;
    std::vector<std::uint32_t> numbers_;
    std::uint32_t highest_ = 0;
    std::function<void(std::size_t, DiffChoice)> chosen_;
};

} // namespace vermilion::ui
