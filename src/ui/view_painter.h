// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Paints the rows of a view of our own text: their grounds, marks, letters and what is selected.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "text/own_text.h"
#include "text/text_layout.h"
#include "ui/own_view.h"
#include "ui/row_painter.h"

namespace vermilion::ui {

class ViewPainter {
public:
    void set_looks(OwnViewLooks looks) { looks_ = std::move(looks); }
    const OwnViewLooks& looks() const { return looks_; }
    // Of the letters that an input method has not finished, counted from the first of them.
    void set_unfinished_looks(PangoAttrList* looks); // borrowed; may be null
    // How the letters of a line look, those among them; null for a plain line. The caller frees it.
    PangoAttrList* letters(const OwnText& text, TextLayout& layout, int line) const;
    // How what is selected looks: a ground without a colour is a shade of the text's, and letters
    // without one keep theirs.
    struct Selected {
        std::optional<GdkRGBA> ground;
        std::optional<GdkRGBA> letters;
    };

    // Where things stand in the view, in pixels.
    struct Place {
        TextLayout::Row top;
        double left = 0;     // of the text
        double height = 1;   // of a row
        double baseline = 0; // from a row's top
    };
    void paint(GtkWidget* view, GtkSnapshot* snapshot, const OwnText& text, TextLayout& layout,
               const Place& place, const Selected& selected);

    // Nothing of the last picture is used again.
    void forget();

private:
    void paint_ground(GtkSnapshot* snapshot, const LineLayout& line, TextLayout::Row row,
                      double left, double y);
    void paint_dots(GtkSnapshot* snapshot, const LineLayout& line, TextLayout::Row row, double left,
                    double y);
    // What `ask` marks of the part of a row that is in view, as the places of the shown line.
    using Ask = std::function<void(int line, int from, int to, std::vector<OwnViewMark>& marks)>;
    void gather(const Ask& ask, const LineLayout& line, TextLayout::Row row, double left);
    int shown(int place) const;
    int own(int place) const; // and back
    std::vector<LineLayout::Stretch> selected_in(const TextSelection& selection, int start,
                                                 const LineLayout& line, int row,
                                                 double left) const;
    void paint_selected(GtkSnapshot* snapshot, const std::shared_ptr<const LineLayout>& line,
                        TextLayout::Row row, double left, double y);
    PangoAttrList* letters_of(int line, bool coloured) const;

    OwnViewLooks looks_;
    std::shared_ptr<PangoAttrList> unfinished_looks_;
    // For the picture at hand.
    const OwnText* text_ = nullptr;
    TextLayout* layout_ = nullptr;
    TextState shown_;         // the text, with what is unfinished
    TextSelection selection_; // in that
    int unfinished_at_ = 0;
    int unfinished_ = 0; // characters
    double height_ = 1;
    double baseline_ = 0;
    int width_ = 0;
    GdkRGBA colour_{};
    Selected selected_;
    std::vector<OwnViewMark> marks_; // of the line that is painted

    RowPainter painter_;
    RowPainter selected_painter_; // the same letters in the colour of what is selected
};

} // namespace vermilion::ui
