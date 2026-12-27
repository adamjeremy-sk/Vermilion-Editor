// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The languages that the program can colour, and the language of a file from its name.

#pragma once

#include <string>

#include "core/language_list.h"

namespace vermilion::ui {

// Makes the language files and the colour schemes that are compiled into the program readable as
// resources: once, however often it is called.
void register_colour_resources();

// Every language file that is compiled into the program (res/languages). Main loop only.
LanguageList& languages();

// The language that colours the text of `file` (a path or a bare name), for the editor and the
// Compare window alike: from its base name, as a whole-name pattern such as "CMakeLists.txt" wants
// it, and from the content type that GIO guesses from that name alone, because some languages are
// found only by it ("Makefile"). Null (plain text) when nothing matches. It stays in languages().
const LanguageInfo* language_of_file(const std::string& file);

} // namespace vermilion::ui
