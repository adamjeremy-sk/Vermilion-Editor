// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// How wide the letters of a line are and where it may wrap, as Pango knows it.

#pragma once

#include <pango/pango.h>

#include <string_view>

#include "text/line_layout.h"

namespace vermilion::ui {

// The line is valid UTF-8 without its end. A line without a letter that has a direction goes with
// the context. `looks` may be nothing; its places are bytes of the line. The time it takes grows
// with the line and no faster, whatever is in it; a PangoLayout's does not. In a font whose letters
// are equally wide, a line of ordinary letters (Latin, Greek, Cyrillic) takes next to nothing.
// `wrap` false: where a row may begin is told only behind blanks, to cut a line for painting.
MeasuredLine pango_measure(PangoContext* context, std::string_view line, PangoAttrList* looks,
                           bool wrap);

} // namespace vermilion::ui
