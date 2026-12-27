// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The languages that the program can colour, and the language of a file from its name.

#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "core/language_list.h"

namespace vermilion::ui {

// Makes the language files and the colour schemes that are compiled into the program readable as
// resources: once, however often it is called.
void register_colour_resources();

// Every language file that is compiled into the program (res/languages), and those of
// use_personal_languages(). Main loop only.
LanguageList& languages();

// What came of reading the folder for language files of one's own.
struct PersonalLanguages {
    std::size_t files = 0; // that are used
    std::vector<LanguageRefusal> refused;
};

// With `on`, reads that folder (core/language_folder.h), again if it was read before; without,
// forgets what was read there and never looks at it. The texts that are open keep their languages
// until they are given one again.
PersonalLanguages use_personal_languages(bool on);

// Whom to tell that a language has stopped (LineHighlighter::stopped()), with its name: nobody
// at first, and nobody for an empty function.
void listen_for_stopped_language(std::function<void(const std::string& name)> listener);
void tell_stopped_language(const std::string& name);

// The language that colours the text of `file` (a path or a bare name), for the editor and the
// Compare window alike: from its base name, as a whole-name pattern such as "CMakeLists.txt" wants
// it, and from the content type that GIO guesses from that name alone, because some languages are
// found only by it ("Makefile"). Null (plain text) when nothing matches. It stays in languages().
const LanguageInfo* language_of_file(const std::string& file);

} // namespace vermilion::ui
