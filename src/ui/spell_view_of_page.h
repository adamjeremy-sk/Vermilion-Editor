// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Spell checking of an editor page: its view as the checking asks for it.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <memory>

#include "flow/spell_adapter.h"
#include "flow/spell_checker.h"
#include "text/own_text.h"
#include "ui/page_looks.h"

namespace vermilion::ui {

// By which rules a word is one in a language; null is plain text.
SpellRules spell_rules_of(const LanguageInfo* language);

// The checking of `text` in `view`, a view of our own text whose `looks` say what is code and show
// the misspelt words. They and `checker` are borrowed and outlive it; for `busy` see SpellAdapter.
std::unique_ptr<SpellAdapter> spelling_of(GtkWidget* view, std::shared_ptr<OwnText> text,
                                          PageLooks& looks, SpellChecker& checker,
                                          std::function<bool()> busy);

} // namespace vermilion::ui
