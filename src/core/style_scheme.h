// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The colours of a text: what each style looks like, read from a scheme file in GtkSourceView's
// format.

#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "core/language.h"
#include "core/result.h"

namespace vermilion {

// What a style sets; the rest shows through from the style under it. Colours are "#RRGGBB".
struct TextStyle {
    std::optional<std::string> foreground;
    std::optional<std::string> background;
    std::optional<std::string> line_background;
    std::optional<bool> bold;
    std::optional<bool> italic;
    std::optional<bool> underline;
    std::optional<bool> strikethrough;
    std::optional<double> scale; // of the size of the letters

    bool empty() const;
    // This style with `top` over it. Their sizes multiply.
    TextStyle under(const TextStyle& top) const;
    bool operator==(const TextStyle& other) const;
    bool operator!=(const TextStyle& other) const { return !(*this == other); }
};

class StyleScheme {
public:
    // `parent` has the styles and the colours that the file itself does not; it may be null.
    static Result<std::shared_ptr<const StyleScheme>>
    read(std::string_view text, std::shared_ptr<const StyleScheme> parent);

    const std::string& id() const { return id_; }

    // The style with this name, or null when neither the scheme nor its parents have it.
    const TextStyle* find(const std::string& name) const;
    // The style that a language calls `name`: the scheme's own, or else the one that stands in for
    // it (Language::style_above). Null when there is none.
    const TextStyle* find(const std::string& name, const Language& language) const;

private:
    std::optional<std::string> colour(const std::string& name) const;

    std::string id_;
    std::shared_ptr<const StyleScheme> parent_;
    std::map<std::string, std::string> colours_;
    std::map<std::string, TextStyle> styles_;
};

} // namespace vermilion
