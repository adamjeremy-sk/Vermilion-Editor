// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What the widget of our own text is made of, for own_view.cpp and own_view_class.cpp alone.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <memory>

#include "text/cursor_moves.h"
#include "text/own_text.h"
#include "text/text_layout.h"
#include "ui/row_scroll.h"
#include "ui/selection_look.h"
#include "ui/view_clipboard.h"
#include "ui/view_cursor.h"
#include "ui/view_drag.h"
#include "ui/view_painter.h"
#include "ui/view_typing.h"

namespace vermilion::ui {

struct OwnViewParts {
    explicit OwnViewParts(GtkWidget* widget)
        : view(widget), scroll(widget), selection(widget), cursor(widget) {}

    GtkWidget* view;
    // These are there once own_view_new() is done; GTK sets the adjustments before.
    std::shared_ptr<OwnText> kept; // the same, when the view keeps it
    OwnText* text = nullptr;
    std::unique_ptr<TextLayout> layout;
    std::unique_ptr<CursorMoves> moves;
    std::unique_ptr<EditedText::Listener> edited;
    std::unique_ptr<EditedText::Listener> selected;

    RowScroll scroll;
    GtkWidget* gutter = nullptr; // a child of the view
    ViewPainter painter;
    SelectionLook selection;
    ViewCursor cursor;
    std::unique_ptr<ViewTyping> typing;
    std::unique_ptr<ViewClipboard> clipboard;
    std::unique_ptr<ViewDrag> drag;

    std::function<void()> font_told;
    std::function<void()> going;

    bool wrap = false; // as every document opens
    int tab_blanks = 4;
    double height = 1;   // of a row
    double baseline = 0; // from the top of a row
    GtkScrollablePolicy across_policy = GTK_SCROLL_MINIMUM;
    GtkScrollablePolicy down_policy = GTK_SCROLL_MINIMUM;
};

// The height and the baseline of every row, and the width of a tab: what the font says. A letter of
// another font can be taller; it then reaches into the row beside it, and all rows stay the same.
LineRoom own_view_room(OwnViewParts& parts);

} // namespace vermilion::ui

G_BEGIN_DECLS
#define VERMILION_TYPE_OWN_VIEW (vermilion_own_view_get_type())
G_DECLARE_FINAL_TYPE(VermilionOwnView, vermilion_own_view, VERMILION, OWN_VIEW, GtkWidget)
G_END_DECLS

struct _VermilionOwnView {
    GtkWidget parent;
    vermilion::ui::OwnViewParts* parts;
};
