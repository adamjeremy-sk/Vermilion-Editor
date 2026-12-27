// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The strip at the left of a text view: columns that have something to show beside each line.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <vector>

namespace vermilion::ui {

// A line of the view's text that is in view, in the gutter's coordinates.
struct GutterLine {
    int number = 0; // from 0
    int top = 0;
    int height = 0;       // 0 for one that is hidden
    int first_height = 0; // of its first row, when the line is wrapped
    bool cursor = false;  // the cursor is in it
    bool pointer = false; // the mouse pointer is over this column beside it
};

class GutterColumn {
public:
    GutterColumn() = default;
    virtual ~GutterColumn() = default;
    GutterColumn(const GutterColumn&) = delete;
    GutterColumn& operator=(const GutterColumn&) = delete;

    // In pixels; 0 while the column is not shown.
    virtual int width() const = 0;
    // Before the lines of a drawing. `gutter` has the font and the colour of the gutter.
    virtual void begin(GtkWidget* /*gutter*/) {}
    // Draws from (0, line.top) to (width(), line.top + line.height).
    virtual void draw(GtkSnapshot* snapshot, const GutterLine& line) = 0;
    // The primary button on a line: whether the column takes it, and what it does then.
    virtual bool takes_click(int /*line*/) const { return false; }
    virtual void clicked(const GtkTextIter& /*line*/, int /*presses*/, GdkModifierType /*keys*/) {}
};

// The gutter of `view`, as a new widget with the CSS name "gutter" that the view takes over, with
// its columns from the left to the right (borrowed: they outlive the view's drawing, or
// text_gutter_clear() is called first). `line_colour` gives the background of the cursor's line
// there; it may be empty, and may answer null for none.
GtkWidget* text_gutter_new(GtkTextView* view, std::vector<GutterColumn*> columns,
                           std::function<const GdkRGBA*()> line_colour);
void text_gutter_clear(GtkWidget* gutter);
const std::vector<GutterColumn*>& text_gutter_columns(GtkWidget* gutter);

// After a change of a column's width().
void text_gutter_measure(GtkWidget* gutter);

// Where a column stands in the gutter, and what a press of the primary button at (x, y) of the
// gutter does; false when nothing takes it. (Also for the tests.)
bool text_gutter_press(GtkWidget* gutter, double x, double y, int presses, GdkModifierType keys);

} // namespace vermilion::ui
