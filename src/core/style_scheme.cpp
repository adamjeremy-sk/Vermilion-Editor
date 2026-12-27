// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// StyleScheme: the elements of a scheme file, and the search through the parents.

#include "core/style_scheme.h"

#include <glib.h>

#include <utility>

#include "core/markup.h"

namespace vermilion {

namespace {

template <typename T>
void put(std::optional<T>* under, const std::optional<T>& top) {
    if (top.has_value()) {
        *under = top;
    }
}

std::optional<bool> yes_or_no(const std::string* value) {
    if (value == nullptr) {
        return std::nullopt;
    }
    return g_ascii_strcasecmp(value->c_str(), "true") == 0 ||
           g_ascii_strcasecmp(value->c_str(), "yes") == 0 || *value == "1";
}

// A number, or one of the words for the sizes that Pango has.
std::optional<double> size_of(const std::string& value) {
    constexpr std::pair<const char*, double> kWords[] = {{"xx-small", 0.5787037037037},
                                                         {"x-small", 0.6944444444444},
                                                         {"small", 0.8333333333333},
                                                         {"medium", 1.0},
                                                         {"large", 1.2},
                                                         {"x-large", 1.44},
                                                         {"xx-large", 1.728}};
    for (const auto& [word, scale] : kWords) {
        if (g_ascii_strcasecmp(value.c_str(), word) == 0) {
            return scale;
        }
    }
    const double number = g_ascii_strtod(value.c_str(), nullptr);
    return number > 0.0 ? std::optional<double>(number) : std::nullopt;
}

} // namespace

bool TextStyle::empty() const {
    return *this == TextStyle{};
}

bool TextStyle::operator==(const TextStyle& other) const {
    return foreground == other.foreground && background == other.background &&
           line_background == other.line_background && bold == other.bold &&
           italic == other.italic && underline == other.underline &&
           strikethrough == other.strikethrough && scale == other.scale;
}

TextStyle TextStyle::under(const TextStyle& top) const {
    TextStyle both = *this;
    put(&both.foreground, top.foreground);
    put(&both.background, top.background);
    put(&both.line_background, top.line_background);
    put(&both.bold, top.bold);
    put(&both.italic, top.italic);
    put(&both.underline, top.underline);
    put(&both.strikethrough, top.strikethrough);
    if (top.scale.has_value()) {
        both.scale = scale.value_or(1.0) * *top.scale;
    }
    return both;
}

// A colour of the file's own list, or one that is written out.
std::optional<std::string> StyleScheme::colour(const std::string& name) const {
    if (!name.empty() && name[0] == '#') {
        return name;
    }
    for (const StyleScheme* at = this; at != nullptr; at = at->parent_.get()) {
        if (const auto found = at->colours_.find(name); found != at->colours_.end()) {
            return found->second;
        }
    }
    return std::nullopt;
}

Result<std::shared_ptr<const StyleScheme>>
StyleScheme::read(std::string_view text, std::shared_ptr<const StyleScheme> parent) {
    using Read = Result<std::shared_ptr<const StyleScheme>>;
    const Result<MarkupNode> root = parse_markup(text);
    if (!root.is_ok()) {
        return Read::err(root.error());
    }
    const std::string* id = root.value().attribute("id");
    if (root.value().name != "style-scheme" || id == nullptr) {
        return Read::err(Error{"it is not a style scheme"});
    }
    auto made = std::make_shared<StyleScheme>();
    made->id_ = *id;
    made->parent_ = std::move(parent);
    for (const MarkupNode& node : root.value().children) {
        const std::string* name = node.attribute("name");
        if (name == nullptr) {
            continue;
        }
        if (node.name == "color") {
            const std::string* value = node.attribute("value");
            made->colours_[*name] = value != nullptr ? *value : "";
        } else if (node.name == "style") {
            TextStyle style;
            if (const std::string* other = node.attribute("use-style"); other != nullptr) {
                const TextStyle* found = made->find(*other);
                if (found == nullptr) {
                    return Read::err(Error{"there is no style \"" + *other + "\""});
                }
                style = *found;
            }
            const std::pair<const char*, std::optional<std::string>*> colours[] = {
                {"foreground", &style.foreground},
                {"background", &style.background},
                {"line-background", &style.line_background}};
            for (const auto& [key, place] : colours) {
                if (const std::string* value = node.attribute(key); value != nullptr) {
                    *place = made->colour(*value);
                }
            }
            put(&style.bold, yes_or_no(node.attribute("bold")));
            put(&style.italic, yes_or_no(node.attribute("italic")));
            put(&style.strikethrough, yes_or_no(node.attribute("strikethrough")));
            if (const std::string* line = node.attribute("underline"); line != nullptr) {
                style.underline = *line != "none" && *line != "false";
            }
            if (const std::string* size = node.attribute("scale"); size != nullptr) {
                style.scale = size_of(*size);
            }
            made->styles_[*name] = std::move(style);
        }
    }
    return Read::ok(std::move(made));
}

const TextStyle* StyleScheme::find(const std::string& name) const {
    for (const StyleScheme* at = this; at != nullptr; at = at->parent_.get()) {
        if (const auto found = at->styles_.find(name); found != at->styles_.end()) {
            return &found->second;
        }
    }
    return nullptr;
}

const TextStyle* StyleScheme::find(const std::string& name, const Language& language) const {
    constexpr int kMostSteps = 50; // two styles may stand in for each other
    std::string at = name;
    for (int step = 0; step < kMostSteps; ++step) {
        if (const TextStyle* found = find(at); found != nullptr) {
            return found;
        }
        const auto above = language.style_above.find(at);
        if (above == language.style_above.end()) {
            return nullptr;
        }
        at = above->second;
    }
    return nullptr;
}

} // namespace vermilion
