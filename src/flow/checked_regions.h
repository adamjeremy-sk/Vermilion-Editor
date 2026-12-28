// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What of a text spell checking looks at: all but the parts whose language says no.

#pragma once

#include <functional>
#include <vector>

#include "core/highlight_line.h"
#include "core/spell_piece.h"
#include "text/edited_text.h"

namespace vermilion {

// From `from` up to `to`, counted from `from`, in order. `classes` gives the parts of a line that
// are something else than plain text, in bytes of the line and in order; what it gives holds until
// the next call.
std::vector<CharRange>
checked_regions(const EditedText& text, int from, int to,
                const std::function<const std::vector<LineLooks::Classes>&(int line)>& classes);

} // namespace vermilion
