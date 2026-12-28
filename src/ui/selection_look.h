// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The colours that the desktop's theme has for selected text.

#pragma once

#include <gtk/gtk.h>

#include "ui/view_painter.h"

namespace vermilion::ui {

// A theme gives them to the style node "textview text selection", and GTK tells nobody what is
// behind letters. So the view has these nodes as children that nobody sees, and what GTK would
// paint for them is looked at. The view allocates them with place() and calls drop() when it is
// disposed of.
class SelectionLook {
public:
    // `view` is borrowed: this object goes with it. Its style node is a "textview".
    explicit SelectionLook(GtkWidget* view);

    SelectionLook(const SelectionLook&) = delete;
    SelectionLook& operator=(const SelectionLook&) = delete;

    void place() const;
    void drop();

    // While the view is drawn, as it is with or without the keyboard.
    ViewPainter::Selected colours() const;

private:
    void focus_changed() const;

    GtkWidget* view_;
    GtkWidget* text_ = nullptr;     // the view's child
    GtkWidget* selected_ = nullptr; // the child of that
};

} // namespace vermilion::ui
