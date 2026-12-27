// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Reads a language from its file, in the format of GtkSourceView's language files (version 2.0).

#pragma once

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>

#include "core/language.h"
#include "core/result.h"

namespace vermilion {

// The text of the file that describes the language with this id, or nothing when there is none.
using LanguageSource = std::function<std::optional<std::string>(const std::string& id)>;

// The language `id` with everything that its file takes from the files of others. A file can name
// its own parts again and again and grow without end that way, so there is a limit for the length
// of the patterns and of the names, for the contexts inside each other and for the files that lead
// to further files: far above what the program's own need, and beyond it the language is refused.
// `trusted`: whether its file comes with the program (LanguagePattern::make). `until`, by the
// monotonic clock: what is not read by then is refused too.
Result<std::shared_ptr<const Language>>
read_language(const std::string& id, const LanguageSource& source, bool trusted = true,
              std::int64_t until = std::numeric_limits<std::int64_t>::max());

} // namespace vermilion
