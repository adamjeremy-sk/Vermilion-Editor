// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A part of a line as it was measured: the letters are painted where the cursor finds them.

#pragma once

#include <pango/pango.h>

#include <memory>
#include <string_view>
#include <vector>

#include "gtkx/object_ptr.h"
#include "text/line_layout.h"

namespace vermilion {

// The font of each part of a line, from the start of the line on, in characters. Blanks and signs
// belong to no script: Pango gives them the font of the letters before them, which a part of the
// line by itself does not have any more.
struct LineFonts {
    struct FreeFont {
        void operator()(PangoFontDescription* font) const { pango_font_description_free(font); }
    };
    struct Part {
        int from = 0; // up to the next part
        std::unique_ptr<PangoFontDescription, FreeFont> font;
    };
    std::vector<Part> parts;
};

} // namespace vermilion

namespace vermilion::ui {

// The layout of `text`, which are the letters of the line from the place `from` on, all of one
// direction and without a tab (LineLayout::Piece). They go in that direction whatever they do by
// themselves: what turned them may stand before them. `looks` are for the bytes of `text`, or
// nothing; `fonts` are the line's, or nothing.
gtkx::ObjectPtr<PangoLayout> piece_layout(PangoContext* context, std::string_view text, int from,
                                          bool right_to_left, PangoAttrList* looks,
                                          const LineFonts* fonts);

} // namespace vermilion::ui
