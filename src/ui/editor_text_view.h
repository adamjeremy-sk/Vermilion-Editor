// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The text view of an editor page: a code view that draws a dotted line under misspelt words.

#pragma once

#include <gtk/gtk.h>

#include "text/text_ranges.h"

namespace vermilion::ui {

// The colours of the dotted line: on the classic light scheme's white and on the dark scheme
// (LB-34, "dotted red, classic"), each readable on its scheme's current-line band too.
inline constexpr const char* kMisspeltLight = "#D0021B";
inline constexpr const char* kMisspeltDark = "#FF6464";

// The dots: squares this many pixels a side, one every kMisspeltPeriod pixels, along the bottom of
// the word's line.
inline constexpr int kMisspeltDot = 2;
inline constexpr int kMisspeltPeriod = 4;

// A new editor text view showing `buffer`, as a floating reference like any new widget: a final
// subclass of the code view (ui/code_view.h). In the layer above the text it draws, under every
// range given to editor_text_view_set_underline() that is in view, a row of
// kMisspeltDot-pixel dots every kMisspeltPeriod pixels at the bottom of each display line the range
// covers, in the colour of editor_text_view_set_underline_colour() (kMisspeltLight until it is
// set). Everything else is a plain code view.
GtkWidget* editor_text_view_new(GtkTextBuffer* buffer);

// The ranges that are underlined, as they are at each drawing (borrowed: they stay until others or
// none are given); nullptr underlines nothing. Redraws the view.
void editor_text_view_set_underline(GtkWidget* view, const TextRanges* ranges);

// The colour of the dots; redraws the view.
void editor_text_view_set_underline_colour(GtkWidget* view, const GdkRGBA& colour);
GdkRGBA editor_text_view_underline_colour(GtkWidget* view);

// True when `widget` is an editor text view; false for any other widget and for nullptr.
bool is_editor_text_view(GtkWidget* widget);

} // namespace vermilion::ui
