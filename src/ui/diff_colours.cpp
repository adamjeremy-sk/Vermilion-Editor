// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The diff row colours: the style names, the built-in colours and the lookup in a scheme.

#include "ui/diff_colours.h"

#include <cstddef>

#include "ui/editor_scheme.h"

namespace vermilion::ui {

namespace {

// The dark ones were chosen with the colours of the code in mind: one that can be read on the page
// (4.5 to 1, as WCAG asks) keeps that on a row and 3.5 on the current change, where a comment keeps
// it whole. And removed and added rows differ in blue, too, for who sees no red or no green. The
// light ones are Adam's choice (2026-12-28): stronger rows go before that rule there.
//
// The colour of each RowShade as text, indexed by its value, in the light and the dark scheme
// file; None is never read.
constexpr std::array<const char*, kRowShadeCount> kLight = {"",        "#FFC8C8", "#C8F0C8",
                                                            "#FFEC9E", "#E2E2E2", "#CFCFCF"};
constexpr std::array<const char*, kRowShadeCount> kDark = {"",        "#461529", "#0F2D1B",
                                                           "#2D2706", "#262626", "#3C3C3C"};
// The band colour of each RowShade as text, indexed by its value; None and Marker are never read.
constexpr std::array<const char*, kRowShadeCount> kBandLight = {"",        "#FF9494", "#8CDC8C",
                                                                "#FFD84D", "#CACACA", ""};
constexpr std::array<const char*, kRowShadeCount> kBandDark = {"",        "#651C3A", "#0F4025",
                                                               "#413808", "#343434", ""};
// The colour of the text of a marker row as text, in the light and the dark scheme file.
constexpr char kMarkerTextLight[] = "#505050";
constexpr char kMarkerTextDark[] = "#B4B4B4";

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

GdkRGBA diff_shade_colour(const StyleScheme* scheme, RowShade shade, bool dark) {
    return scheme_colour(scheme, diff_shade_style(shade), &TextStyle::line_background,
                         diff_shade_fallback(shade, dark));
}

std::array<GdkRGBA, kRowShadeCount> diff_shade_colours(const StyleScheme* scheme, bool dark) {
    std::array<GdkRGBA, kRowShadeCount> colours{};
    for (std::size_t index = 0; index < kRowShadeCount; index++) {
        colours[index] = diff_shade_colour(scheme, static_cast<RowShade>(index), dark);
    }
    return colours;
}

GdkRGBA diff_marker_text_fallback(bool dark) {
    GdkRGBA colour{};
    gdk_rgba_parse(&colour, dark ? kMarkerTextDark : kMarkerTextLight);
    return colour;
}

GdkRGBA diff_marker_text_colour(const StyleScheme* scheme, bool dark) {
    return scheme_colour(scheme, diff_shade_style(RowShade::Marker), &TextStyle::foreground,
                         diff_marker_text_fallback(dark));
}

const char* diff_band_style(RowShade shade) {
    switch (shade) {
    case RowShade::Removed:
        return "vermilion:diff-current-removed";
    case RowShade::Added:
        return "vermilion:diff-current-added";
    case RowShade::Changed:
        return "vermilion:diff-current-changed";
    case RowShade::Filler:
        return "vermilion:diff-current-filler";
    case RowShade::Marker:
        break;
    case RowShade::None:
        break;
    }
    return nullptr;
}

GdkRGBA diff_band_fallback(RowShade shade, bool dark) {
    if (diff_band_style(shade) == nullptr) {
        return GdkRGBA{};
    }
    const std::size_t index = static_cast<std::size_t>(shade);
    GdkRGBA colour{};
    gdk_rgba_parse(&colour, dark ? kBandDark[index] : kBandLight[index]);
    return colour;
}

std::array<GdkRGBA, kRowShadeCount> diff_band_colours(const StyleScheme* scheme, bool dark) {
    std::array<GdkRGBA, kRowShadeCount> colours{};
    for (std::size_t index = 0; index < kRowShadeCount; index++) {
        const RowShade shade = static_cast<RowShade>(index);
        colours[index] = scheme_colour(scheme, diff_band_style(shade), &TextStyle::line_background,
                                       diff_band_fallback(shade, dark));
    }
    return colours;
}

GdkRGBA diff_word_colour(bool dark) {
    return dark ? GdkRGBA{0.0f, 0.0f, 0.0f, 0.75f} : GdkRGBA{0.90f, 0.55f, 0.0f, 0.35f};
}

} // namespace vermilion::ui
