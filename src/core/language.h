// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A language as its file describes it: the contexts of its text, what starts and ends each of them,
// and the style each has.

#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/language_pattern.h"

namespace vermilion {

using PatternPtr = std::shared_ptr<const LanguagePattern>;

// What a part of a text is, beside its style: a set of these bits.
enum LanguageClass : std::uint8_t {
    kClassComment = 1,
    kClassString = 2,
    kClassPath = 4,
    kClassNoSpellCheck = 8,
};

struct ContextDefinition;

// A context that may start inside another.
struct ContextChild {
    const ContextDefinition* definition = nullptr;
    // With `own_style`, `style` ("" for none) goes before the definition's.
    std::string style;
    bool own_style = false;
};

// A group of a pattern that has a style or classes of its own.
struct ContextGroup {
    enum class Where { Match, Start, End };
    Where where = Where::Match;
    int number = 0;
    std::string name; // before `number`, when it is not empty
    std::string style;
    std::uint8_t classes_on = 0;
    std::uint8_t classes_off = 0;
};

struct ContextDefinition {
    std::string id;
    // A simple context is one match. A container goes from `start` to `end`, and others may start
    // inside it; one without a start is only a list of others.
    PatternPtr match;
    PatternPtr start;
    PatternPtr end;
    std::string end_text; // instead of `end`, when it depends on what `start` has matched
    std::string style;    // "" for none
    std::uint8_t classes_on = 0;
    std::uint8_t classes_off = 0;
    std::vector<ContextChild> children;
    std::vector<ContextGroup> groups;
    bool extends_parent = true; // the parent cannot end while it is open
    bool ends_parent = false;
    bool ends_at_line_end = false;
    bool first_line_only = false;
    bool once_only = false;
    bool style_inside = false; // its own style leaves out its start and its end

    bool container() const { return match == nullptr; }
    bool has_end() const { return end != nullptr || !end_text.empty(); }
};

struct Language {
    std::string id;
    std::string name;
    std::string section;
    const ContextDefinition* root = nullptr;
    bool trusted = true; // it comes with the program
    std::deque<ContextDefinition> definitions;
    // The style that takes the place of one that a scheme does not have.
    std::unordered_map<std::string, std::string> style_above;
};

} // namespace vermilion
