// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The widget that draws a text of our own, to be put into a scrolled window.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "text/cursor_moves.h"
#include "text/own_text.h"
#include "text/text_layout.h"
#include "ui/text_gutter.h"

namespace vermilion::ui {

class RowScroll;
class ViewClipboard;
class ViewCursor;
class ViewDrag;
class ViewTyping;

// A colour behind characters of a line.
struct OwnViewMark {
    int from = 0;
    int to = 0;
    GdkRGBA colour{};
};

// How the lines look. Each may be empty, and is asked for the lines in view alone. After a change
// of what they answer, own_view_look_again().
struct OwnViewLooks {
    // Before the view is laid out: about the lines from `first` up to `last` will be in view.
    std::function<void(int first, int last)> prepare;
    // How the letters look, in bytes of the line; null for a plain line. The caller frees it.
    // Colours behind letters are marks, since what is selected covers them.
    std::function<PangoAttrList*(int line)> letters;
    // Adds what is marked, in the order of drawing: of the characters from `from` up to `to` of the
    // line, since a line can be long; what goes beyond them does no harm.
    std::function<void(int line, int from, int to, std::vector<OwnViewMark>& marks)> marks;
    // The same for a row of dots under the letters, over everything else.
    std::function<void(int line, int from, int to, std::vector<OwnViewMark>& marks)> dots;
    // A colour for the whole width of a line; null for none.
    std::function<const GdkRGBA*(int line)> ground;
};

// A new view of `text`, which must outlive it, as a floating reference. It draws the rows in view
// and what is selected, follows the text's edits, and scrolls by whole rows (ui/row_scroll.h). Main
// loop only.
//
// At first it is for reading: with the mouse and the keys the text is selected (a double click
// takes a word, a triple one a line) and copied, as plain text. It does not change it, and shows no
// cursor: so the keys scroll, and with Shift they select. With own_view_cursor().set_on() the keys
// move a cursor, and with own_view_set_editable() the text can be edited.
GtkWidget* own_view_new(OwnText& text);
// The same for a text that the view keeps as long as it lives.
GtkWidget* own_view_new(std::shared_ptr<OwnText> text);

ViewCursor& own_view_cursor(GtkWidget* view); // ui/view_cursor.h
ViewTyping& own_view_typing(GtkWidget* view); // ui/view_typing.h
ViewClipboard& own_view_clipboard(GtkWidget* view);
ViewDrag& own_view_drag(GtkWidget* view);
void own_view_set_editable(GtkWidget* view, bool on);
// For ViewTyping: letters that are not finished stand at a place (text/text_layout.h) and look as
// the input method says (borrowed); none when `letters` is empty.
void own_view_show_unfinished(GtkWidget* view, int at, std::string letters, PangoAttrList* looks);

bool is_own_view(GtkWidget* widget);

// How high a row is in the context's font, in whole pixels: the nearest to what the font says,
// which is a fraction on newer systems.
int own_view_row_height_in(PangoContext* context);

void own_view_set_wrap(GtkWidget* view, bool wrap);
void own_view_set_tab_width(GtkWidget* view, int blanks);
int own_view_tab_width(GtkWidget* view);

void own_view_set_looks(GtkWidget* view, OwnViewLooks looks);
// The letters of the lines from `first` up to `last` look different; the rest is asked for at each
// drawing, and needs nothing but gtk_widget_queue_draw().
void own_view_look_again(GtkWidget* view, int first, int last);

// The columns of a gutter at the left (ui/text_gutter.h; borrowed, until others are set), and the
// colour of the cursor's line there; none takes it away. Null without one.
void own_view_set_columns(GtkWidget* view, std::vector<GutterColumn*> columns,
                          std::function<const GdkRGBA*()> line_colour);
GtkWidget* own_view_gutter(GtkWidget* view);

// Where everything stands, in rows; an x is counted from the left edge of the text. After folding
// lines: gtk_widget_queue_allocate().
OwnText& own_view_text(GtkWidget* view);
TextLayout& own_view_layout(GtkWidget* view);
double own_view_row_height(GtkWidget* view);
CursorMoves& own_view_moves(GtkWidget* view);
RowScroll& own_view_scroll(GtkWidget* view);
// Scrolls only as far as it takes to have what is selected in view, with some rows around it; its
// end, when that goes over several lines.
void own_view_show_cursor(GtkWidget* view);

// Where a place is drawn: its row's height, one pixel wide.
GdkRectangle own_view_rectangle_of(GtkWidget* view, int place);
// `font` is called when the letters are measured anew: a column of the gutter may need other room.
// `going` is called once, before the view gives up its children: a popover on it has to be gone.
void own_view_set_told(GtkWidget* view, std::function<void()> font);
void own_view_set_going(GtkWidget* view, std::function<void()> going);

// The row at a point of the view, the last one for a point below it; and the nearest place there.
TextLayout::Row own_view_row_at(GtkWidget* view, double y);
int own_view_place_at(GtkWidget* view, double x, double y);
// The line at a height of the view; -1 where there is none.
int own_view_line_at(GtkWidget* view, double y);

} // namespace vermilion::ui
