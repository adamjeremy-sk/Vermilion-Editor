// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The colours of the editor's text: the light scheme and the dark one, and what they set in CSS.

#pragma once

#include <gtk/gtk.h>

#include <memory>
#include <optional>
#include <string>

#include "core/style_scheme.h"

namespace vermilion::ui {

// "vermilion-classic" over "classic", or "vermilion-classic-dark" over "classic-dark"
// (res/schemes). Never null: with a file that cannot be read, a scheme that sets
// nothing. Main loop only.
std::shared_ptr<const StyleScheme> editor_scheme(bool dark);

// The colour that `name` sets in `scheme` or in one of its parents: `which` is one of TextStyle's.
// `fallback` when the scheme or the name is null, the scheme has no such style, or the style no
// such colour.
GdkRGBA scheme_colour(const StyleScheme* scheme, const char* name,
                      std::optional<std::string> TextStyle::*which, const GdkRGBA& fallback);

// What a scheme sets for a whole text view (its text, the selection, the cursor and the place
// beside the text), as CSS for views of the class scheme_class().
std::string scheme_css(const StyleScheme& scheme);
std::string scheme_class(const StyleScheme& scheme);

// Gives a text view these colours, in place of those of `before` (may be null).
void set_scheme_class(GtkWidget* view, const StyleScheme* before, const StyleScheme& scheme);

} // namespace vermilion::ui
