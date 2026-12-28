// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What a gutter asks of the text that it stands beside, whoever draws that.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <vector>

#include "text/edited_text.h"

namespace vermilion::ui {

// A line of the text that is in view, in the gutter's coordinates.
struct GutterLine {
    int number = 0; // from 0
    int top = 0;
    int height = 0;       // 0 for one that is hidden
    int first_height = 0; // of its first row, when the line is wrapped
    bool cursor = false;  // the cursor is in it
    bool pointer = false; // the mouse pointer is over this column beside it
};

class GutterText {
public:
    virtual ~GutterText() = default;

    // The view, which has the font and the colour of the text.
    virtual GtkWidget* view() const = 0;
    // What is selected there, and which line begins where. The caller does not keep it: the view
    // may be given another text.
    virtual EditedText& text() const = 0;
    // From the top; hidden ones may be left out.
    virtual std::vector<GutterLine> lines_in_view() const = 0;
    // The line at a height of the gutter; -1 below the last.
    virtual int line_at(double y) const = 0;
    // How far a column may draw into the view, in pixels.
    virtual int margin() const = 0;
};

// Of a code view (ui/code_view.h). It goes when no view is GTK's own any more.
// `text` gives the text that the view has then.
std::unique_ptr<GutterText> gutter_text_of(GtkTextView* view, std::function<EditedText&()> text);

// Of a view of our own text (ui/own_view.h).
std::unique_ptr<GutterText> gutter_text_of(GtkWidget* own_view, EditedText& text);

} // namespace vermilion::ui
