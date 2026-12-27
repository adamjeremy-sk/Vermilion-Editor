// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The references between the contexts of a language, which may name one that comes later or stands
// in another file: they are looked up once every file is read.

#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/language.h"
#include "core/result.h"

namespace vermilion {

// A reference as it is written.
struct ContextReference {
    std::string id;
    std::string style;
    bool own_style = false;
    bool all = false; // not the context itself: every one that may start inside it
};

struct LanguageEntry {
    ContextDefinition* definition = nullptr;
    std::vector<ContextReference> references;
};

// By the full id, and as "@id" the same one however it is replaced.
using LanguageEntries = std::unordered_map<std::string, std::shared_ptr<LanguageEntry>>;

// Puts the replacements (an id, and the one that takes its place) into `entries`, and gives every
// definition its children.
Status link_contexts(LanguageEntries& entries,
                     const std::vector<std::pair<std::string, std::string>>& replacements);

} // namespace vermilion
