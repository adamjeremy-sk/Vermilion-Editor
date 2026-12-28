// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A piece of our own text, for the clipboard and for dragging.

#pragma once

#include <gtk/gtk.h>

#include <vector>

#include "gtkx/object_ptr.h"
#include "text/text_ranges.h"
#include "text/text_state.h"

namespace vermilion::ui {

// Plain text: these parts of a state, one behind the other. It keeps the state, which shares its
// pieces with the document, and makes a copy only for whoever asks for the text; so the whole of a
// large text costs nothing to be copied, or to be told as what is selected.
gtkx::ObjectPtr<GdkContentProvider> text_content(TextState text, std::vector<PlaceRange> parts);

} // namespace vermilion::ui
