// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Spell checking of an editor page: its GTK view as the checking asks for it.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <memory>

#include "flow/spell_adapter.h"
#include "flow/spell_checker.h"

namespace vermilion::ui {

// The checking of the text in `view`, an editor text view (ui/editor_text_view.h), whose colours
// (ui/text_colours.h) say what is code. `view`, which is borrowed, and `checker` outlive it; for
// `busy` see SpellAdapter.
std::unique_ptr<SpellAdapter> spelling_of(GtkWidget* view, SpellChecker& checker,
                                          std::function<bool()> busy);

} // namespace vermilion::ui
