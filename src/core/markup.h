// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A small XML document as a tree: its elements, their attributes and the text inside them.

#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/result.h"

namespace vermilion {

struct MarkupNode {
    std::string name;
    std::vector<std::pair<std::string, std::string>> attributes;
    // The first piece of text directly inside the element that is more than blank space. A comment
    // or an element ends a piece.
    std::string text;
    std::vector<MarkupNode> children;

    // The value of an attribute, or null.
    const std::string* attribute(std::string_view name) const;
};

// The root element of `text`, or what is wrong with it. Entities of the document's own are refused,
// and so are elements more than 100 deep.
Result<MarkupNode> parse_markup(std::string_view text);

} // namespace vermilion
