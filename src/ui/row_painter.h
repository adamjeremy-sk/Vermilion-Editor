// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Paints the letters of a view's rows, and keeps what it painted for the next picture.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <string_view>
#include <vector>

#include "text/line_layout.h"
#include "text/text_state.h"

namespace vermilion::ui {

// For each picture: begin(), then row() for each row in view, then end(). A row that is as it was
// in the last picture is not painted anew, wherever it stands now.
class RowPainter {
public:
    RowPainter() = default;
    ~RowPainter() { forget(); }

    RowPainter(const RowPainter&) = delete;
    RowPainter& operator=(const RowPainter&) = delete;

    void begin(GtkWidget* view, const GdkRGBA& colour);
    // The row `row` of a line that begins at the place `start` of the text: the text's left edge is
    // at `left`, the row's top at `top` and the letters stand `baseline` below it. Only what is in
    // view of `width` is painted. `looks` gives how the letters of the line look, in its bytes, or
    // null; it is asked only when the row is painted anew, and freed here.
    void row(GtkSnapshot* snapshot, const TextState& text, int start,
             std::shared_ptr<const LineLayout> line, int row, double left, double top,
             double baseline, double width, const std::function<PangoAttrList*()>& looks);
    void end() { drop(before_); }

    void forget();

private:
    struct Painted {
        std::shared_ptr<const LineLayout> line;
        int row = 0;
        double left = 0;
        double width = 0;
        GskRenderNode* node = nullptr; // nothing for a row without letters
    };
    static void drop(std::vector<Painted>& painted);
    void piece(GtkSnapshot* snapshot, std::string_view text, PangoAttrList* looks,
               bool right_to_left, double x, double baseline) const;

    GtkWidget* view_ = nullptr;
    GdkRGBA colour_{};
    std::vector<Painted> now_;
    std::vector<Painted> before_; // of the last picture, while there is a new one
};

} // namespace vermilion::ui
