// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The diff row colours: the style names, the built-in colours and the lookup in a scheme.

#include "ui/diff_colours.h"

#include <cstddef>
#include <string>

#include "ui/gtkx/string.h"

namespace vermilion::ui {

namespace {

// The colour of each RowShade as text, indexed by its value, in the light and the dark scheme
// file; None is never read.
constexpr std::array<const char*, kRowShadeCount> kLight = {"",        "#FFC8C8", "#C8F0C8",
                                                            "#FFEC9E", "#E2E2E2", "#CFCFCF"};
constexpr std::array<const char*, kRowShadeCount> kDark = {"",        "#662B2B", "#245A2E",
                                                           "#5A4F1A", "#2C2C2C", "#3C3C3C"};

} // namespace

const char* diff_shade_style(RowShade shade) {
    switch (shade) {
    case RowShade::Removed:
        return "vermilion:diff-removed";
    case RowShade::Added:
        return "vermilion:diff-added";
    case RowShade::Changed:
        return "vermilion:diff-changed";
    case RowShade::Filler:
        return "vermilion:diff-filler";
    case RowShade::Marker:
        return "vermilion:diff-marker";
    case RowShade::None:
        break;
    }
    return nullptr;
}

GdkRGBA diff_shade_fallback(RowShade shade, bool dark) {
    GdkRGBA colour{};
    if (shade == RowShade::None) {
        return colour;
    }
    const std::size_t index = static_cast<std::size_t>(shade);
    gdk_rgba_parse(&colour, dark ? kDark[index] : kLight[index]);
    return colour;
}

GdkRGBA diff_shade_colour(GtkSourceStyleScheme* scheme, RowShade shade, bool dark) {
    const char* name = diff_shade_style(shade);
    if (scheme == nullptr || name == nullptr) {
        return diff_shade_fallback(shade, dark);
    }
    GtkSourceStyle* style = gtk_source_style_scheme_get_style(scheme, name); // borrowed
    if (style == nullptr) {
        return diff_shade_fallback(shade, dark);
    }
    gboolean set = FALSE;
    gchar* raw = nullptr;
    g_object_get(style, "line-background-set", &set, "line-background", &raw, nullptr);
    const std::string text = gtkx::take_string(raw);
    GdkRGBA colour{};
    if (set == FALSE || text.empty() || !gdk_rgba_parse(&colour, text.c_str())) {
        return diff_shade_fallback(shade, dark);
    }
    return colour;
}

std::array<GdkRGBA, kRowShadeCount> diff_shade_colours(GtkSourceStyleScheme* scheme, bool dark) {
    std::array<GdkRGBA, kRowShadeCount> colours{};
    for (std::size_t index = 0; index < kRowShadeCount; index++) {
        colours[index] = diff_shade_colour(scheme, static_cast<RowShade>(index), dark);
    }
    return colours;
}

} // namespace vermilion::ui
