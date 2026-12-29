// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tests of the diff row colours: the style names, the built-in colours (equal to the scheme
// files') and the lookup in schemes with and without the styles, and the colour of the marker
// text. They need no display.

#include "ui/diff_colours.h"

#include <glib.h>
#include <gtest/gtest.h>
#include <gtk/gtk.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "core/diff_fill.h"
#include "core/style_scheme.h"
#include "ui/editor_scheme.h"
#include "ui/languages.h"

namespace {

using vermilion::kRowShadeCount;
using vermilion::RowShade;
using vermilion::StyleScheme;
using vermilion::TextStyle;
using vermilion::ui::diff_band_colours;
using vermilion::ui::diff_band_fallback;
using vermilion::ui::diff_band_style;
using vermilion::ui::diff_marker_text_colour;
using vermilion::ui::diff_marker_text_fallback;
using vermilion::ui::diff_shade_colour;
using vermilion::ui::diff_shade_colours;
using vermilion::ui::diff_shade_fallback;
using vermilion::ui::diff_shade_style;
using vermilion::ui::editor_scheme;

// The five shades that have a colour.
constexpr std::array<RowShade, 5> kShades = {RowShade::Removed, RowShade::Added, RowShade::Changed,
                                             RowShade::Filler, RowShade::Marker};

// The four shades that have a band colour: a change has no Same and no Marker rows.
constexpr std::array<RowShade, 4> kBandShades = {RowShade::Removed, RowShade::Added,
                                                 RowShade::Changed, RowShade::Filler};

// A test scheme: removed and marker set a line background (marker a text colour too), added sets
// only a text background, changed and filler have no style. Its child sets changed and a marker
// style without a text colour, and takes the rest from it.
constexpr char kTestScheme[] = R"(<?xml version="1.0" encoding="UTF-8"?>
<style-scheme id="vermilion-diff-test" name="Diff test" parent-scheme="classic" version="1.0">
  <style name="vermilion:diff-removed" line-background="#123456"/>
  <style name="vermilion:diff-added" background="#ABCDEF"/>
  <style name="vermilion:diff-marker" line-background="#654321" foreground="#13579B"/>
</style-scheme>
)";
constexpr char kChildScheme[] = R"(<?xml version="1.0" encoding="UTF-8"?>
<style-scheme id="vermilion-diff-test-child" name="Diff test child"
              parent-scheme="vermilion-diff-test" version="1.0">
  <style name="vermilion:diff-changed" line-background="#0F0F0F"/>
  <style name="vermilion:diff-marker" line-background="#111111"/>
</style-scheme>
)";
// A band test scheme over the test scheme: the band of removed sets a line background, the band of
// added sets only a text background, the bands of changed and filler have no style.
constexpr char kBandScheme[] = R"(<?xml version="1.0" encoding="UTF-8"?>
<style-scheme id="vermilion-diff-test-band" name="Diff test band"
              parent-scheme="vermilion-diff-test" version="1.0">
  <style name="vermilion:diff-current-removed" line-background="#224466"/>
  <style name="vermilion:diff-current-added" background="#ABCDEF"/>
</style-scheme>
)";

class DiffColoursTest : public ::testing::Test {};

// One of the schemes above, or a parent of the program's own; each is read once.
const StyleScheme* scheme(const std::string& id) {
    static std::map<std::string, std::shared_ptr<const StyleScheme>> read;
    if (read.empty()) {
        const auto add = [](const std::string& text, const std::string& parent) {
            const auto over = parent.empty() ? nullptr : read[parent];
            const auto made = StyleScheme::read(text, over);
            EXPECT_TRUE(made.is_ok());
            read[made.value()->id()] = made.value();
        };
        add(kTestScheme, "");
        add(kChildScheme, "vermilion-diff-test");
        add(kBandScheme, "vermilion-diff-test");
        vermilion::ui::register_colour_resources();
        for (const std::string name : {"classic", "classic-dark"}) {
            const std::unique_ptr<GBytes, decltype(&g_bytes_unref)> file(
                g_resources_lookup_data(
                    ("/io/github/adamjeremy_sk/Vermilion/schemes/" + name + ".xml").c_str(),
                    G_RESOURCE_LOOKUP_FLAGS_NONE, nullptr),
                &g_bytes_unref);
            gsize size = 0;
            const char* data = static_cast<const char*>(g_bytes_get_data(file.get(), &size));
            add(std::string(data, size), "");
        }
    }
    const auto found = read.find(id);
    return found != read.end() ? found->second.get() : nullptr;
}

// "#RRGGBBAA" of `colour`, each part rounded to a byte, so a failure shows the colour.
std::string hex(const GdkRGBA& colour) {
    const auto part = [](float value) { return static_cast<int>(value * 255.0F + 0.5F); };
    char text[16];
    std::snprintf(text, sizeof text, "#%02X%02X%02X%02X", part(colour.red), part(colour.green),
                  part(colour.blue), part(colour.alpha));
    return text;
}

// The line background that the scheme's style sets, parsed; "(no style)" when the scheme has no
// such style and "(not set)" when the style sets no line background.
std::string line_background(const StyleScheme* in, const char* style_id) {
    const TextStyle* style = in->find(style_id);
    if (style == nullptr) {
        return "(no style)";
    }
    GdkRGBA colour{};
    if (!style->line_background.has_value() ||
        !gdk_rgba_parse(&colour, style->line_background->c_str())) {
        return "(not set)";
    }
    return hex(colour);
}

// The text colour that the scheme's style sets, parsed; "(no style)" when the scheme has no such
// style and "(not set)" when the style sets no text colour.
std::string foreground(const StyleScheme* in, const char* style_id) {
    const TextStyle* style = in->find(style_id);
    if (style == nullptr) {
        return "(no style)";
    }
    GdkRGBA colour{};
    if (!style->foreground.has_value() || !gdk_rgba_parse(&colour, style->foreground->c_str())) {
        return "(not set)";
    }
    return hex(colour);
}

TEST_F(DiffColoursTest, TheStyleNamesAreThoseOfTheSchemeFiles) {
    EXPECT_STREQ(diff_shade_style(RowShade::Removed), "vermilion:diff-removed");
    EXPECT_STREQ(diff_shade_style(RowShade::Added), "vermilion:diff-added");
    EXPECT_STREQ(diff_shade_style(RowShade::Changed), "vermilion:diff-changed");
    EXPECT_STREQ(diff_shade_style(RowShade::Filler), "vermilion:diff-filler");
    EXPECT_STREQ(diff_shade_style(RowShade::Marker), "vermilion:diff-marker");
    EXPECT_EQ(diff_shade_style(RowShade::None), nullptr);
}

TEST_F(DiffColoursTest, TheBuiltInColoursAreTheChosenOnes) {
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::Removed, false)), "#FFE7EAFF");
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::Added, false)), "#D3F6D8FF");
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::Changed, false)), "#FFEE9EFF");
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::Filler, false)), "#E2E2E2FF");
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::Marker, false)), "#CFCFCFFF");
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::Removed, true)), "#461529FF");
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::Added, true)), "#0F2D1BFF");
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::Changed, true)), "#2D2706FF");
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::Filler, true)), "#262626FF");
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::Marker, true)), "#3C3C3CFF");
}

TEST_F(DiffColoursTest, TheBuiltInColoursEqualTheSchemeFiles) {
    for (const bool dark : {false, true}) {
        const std::shared_ptr<const StyleScheme> kept = editor_scheme(dark);
        const StyleScheme* in_use = kept.get();
        ASSERT_NE(in_use, nullptr);
        ASSERT_EQ(in_use->id(), dark ? "vermilion-classic-dark" : "vermilion-classic");
        for (const RowShade shade : kShades) {
            const GdkRGBA built_in = diff_shade_fallback(shade, dark);
            EXPECT_EQ(line_background(in_use, diff_shade_style(shade)), hex(built_in))
                << diff_shade_style(shade) << (dark ? " dark" : " light");
            const GdkRGBA from_scheme = diff_shade_colour(in_use, shade, dark);
            EXPECT_TRUE(gdk_rgba_equal(&from_scheme, &built_in)) << diff_shade_style(shade);
        }
    }
}

TEST_F(DiffColoursTest, TheClassicParentsHaveNoDiffStylesSoTheBuiltInColoursAreUsed) {
    for (const bool dark : {false, true}) {
        const StyleScheme* parent = scheme(dark ? "classic-dark" : "classic");
        ASSERT_NE(parent, nullptr);
        for (const RowShade shade : kShades) {
            EXPECT_EQ(line_background(parent, diff_shade_style(shade)), "(no style)");
            EXPECT_EQ(hex(diff_shade_colour(parent, shade, dark)),
                      hex(diff_shade_fallback(shade, dark)));
        }
    }
}

TEST_F(DiffColoursTest, NoneIsClear) {
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::None, false)), "#00000000");
    EXPECT_EQ(hex(diff_shade_fallback(RowShade::None, true)), "#00000000");
    EXPECT_EQ(hex(diff_shade_colour(scheme("vermilion-diff-test"), RowShade::None, false)),
              "#00000000");
    EXPECT_EQ(hex(diff_shade_colour(nullptr, RowShade::None, true)), "#00000000");
}

TEST_F(DiffColoursTest, AStyleThatSetsALineBackgroundGivesItsColourInBothModes) {
    const StyleScheme* test = scheme("vermilion-diff-test");
    ASSERT_NE(test, nullptr);
    for (const bool dark : {false, true}) {
        EXPECT_EQ(hex(diff_shade_colour(test, RowShade::Removed, dark)), "#123456FF");
        EXPECT_EQ(hex(diff_shade_colour(test, RowShade::Marker, dark)), "#654321FF");
    }
}

TEST_F(DiffColoursTest, AMissingStyleOrOneWithoutALineBackgroundGivesTheBuiltInColour) {
    const StyleScheme* test = scheme("vermilion-diff-test");
    ASSERT_NE(test, nullptr);
    ASSERT_EQ(line_background(test, "vermilion:diff-added"), "(not set)");
    ASSERT_EQ(line_background(test, "vermilion:diff-changed"), "(no style)");
    for (const bool dark : {false, true}) {
        for (const RowShade shade : {RowShade::Added, RowShade::Changed, RowShade::Filler}) {
            EXPECT_EQ(hex(diff_shade_colour(test, shade, dark)),
                      hex(diff_shade_fallback(shade, dark)))
                << diff_shade_style(shade) << (dark ? " dark" : " light");
        }
    }
}

TEST_F(DiffColoursTest, AStyleOfAParentSchemeCounts) {
    const StyleScheme* child = scheme("vermilion-diff-test-child");
    ASSERT_NE(child, nullptr);
    EXPECT_EQ(hex(diff_shade_colour(child, RowShade::Changed, false)), "#0F0F0FFF");
    EXPECT_EQ(hex(diff_shade_colour(child, RowShade::Removed, false)), "#123456FF");
    EXPECT_EQ(hex(diff_shade_colour(child, RowShade::Added, true)),
              hex(diff_shade_fallback(RowShade::Added, true)));
}

TEST_F(DiffColoursTest, WithoutASchemeEveryColourIsBuiltIn) {
    for (const bool dark : {false, true}) {
        for (const RowShade shade : kShades) {
            EXPECT_EQ(hex(diff_shade_colour(nullptr, shade, dark)),
                      hex(diff_shade_fallback(shade, dark)));
        }
    }
}

TEST_F(DiffColoursTest, TheColoursOfAPaintAreIndexedByTheShade) {
    const std::array<GdkRGBA, kRowShadeCount> test =
        diff_shade_colours(scheme("vermilion-diff-test"), false);
    EXPECT_EQ(hex(test[static_cast<std::size_t>(RowShade::None)]), "#00000000");
    EXPECT_EQ(hex(test[static_cast<std::size_t>(RowShade::Removed)]), "#123456FF");
    EXPECT_EQ(hex(test[static_cast<std::size_t>(RowShade::Added)]), "#D3F6D8FF");
    EXPECT_EQ(hex(test[static_cast<std::size_t>(RowShade::Changed)]), "#FFEE9EFF");
    EXPECT_EQ(hex(test[static_cast<std::size_t>(RowShade::Filler)]), "#E2E2E2FF");
    EXPECT_EQ(hex(test[static_cast<std::size_t>(RowShade::Marker)]), "#654321FF");
    const std::array<GdkRGBA, kRowShadeCount> dark =
        diff_shade_colours(editor_scheme(true).get(), true);
    EXPECT_EQ(hex(dark[static_cast<std::size_t>(RowShade::None)]), "#00000000");
    EXPECT_EQ(hex(dark[static_cast<std::size_t>(RowShade::Removed)]), "#461529FF");
    EXPECT_EQ(hex(dark[static_cast<std::size_t>(RowShade::Added)]), "#0F2D1BFF");
    EXPECT_EQ(hex(dark[static_cast<std::size_t>(RowShade::Changed)]), "#2D2706FF");
    EXPECT_EQ(hex(dark[static_cast<std::size_t>(RowShade::Filler)]), "#262626FF");
    EXPECT_EQ(hex(dark[static_cast<std::size_t>(RowShade::Marker)]), "#3C3C3CFF");
}

TEST_F(DiffColoursTest, TheBandStyleNamesAreThoseOfTheSchemeFiles) {
    EXPECT_STREQ(diff_band_style(RowShade::Removed), "vermilion:diff-current-removed");
    EXPECT_STREQ(diff_band_style(RowShade::Added), "vermilion:diff-current-added");
    EXPECT_STREQ(diff_band_style(RowShade::Changed), "vermilion:diff-current-changed");
    EXPECT_STREQ(diff_band_style(RowShade::Filler), "vermilion:diff-current-filler");
    EXPECT_EQ(diff_band_style(RowShade::Marker), nullptr);
    EXPECT_EQ(diff_band_style(RowShade::None), nullptr);
}

TEST_F(DiffColoursTest, TheBuiltInBandColoursAreTheChosenOnes) {
    EXPECT_EQ(hex(diff_band_fallback(RowShade::Removed, false)), "#FFC4C9FF");
    EXPECT_EQ(hex(diff_band_fallback(RowShade::Added, false)), "#9AE6A6FF");
    EXPECT_EQ(hex(diff_band_fallback(RowShade::Changed, false)), "#FFD84DFF");
    EXPECT_EQ(hex(diff_band_fallback(RowShade::Filler, false)), "#CACACAFF");
    EXPECT_EQ(hex(diff_band_fallback(RowShade::Removed, true)), "#651C3AFF");
    EXPECT_EQ(hex(diff_band_fallback(RowShade::Added, true)), "#0F4025FF");
    EXPECT_EQ(hex(diff_band_fallback(RowShade::Changed, true)), "#413808FF");
    EXPECT_EQ(hex(diff_band_fallback(RowShade::Filler, true)), "#343434FF");
    for (const bool dark : {false, true}) {
        EXPECT_EQ(hex(diff_band_fallback(RowShade::None, dark)), "#00000000");
        EXPECT_EQ(hex(diff_band_fallback(RowShade::Marker, dark)), "#00000000");
    }
}

TEST_F(DiffColoursTest, TheBuiltInBandColoursEqualTheSchemeFiles) {
    for (const bool dark : {false, true}) {
        const std::shared_ptr<const StyleScheme> kept = editor_scheme(dark);
        const StyleScheme* in_use = kept.get();
        ASSERT_NE(in_use, nullptr);
        const std::array<GdkRGBA, kRowShadeCount> band = diff_band_colours(in_use, dark);
        for (const RowShade shade : kBandShades) {
            const std::string built_in = hex(diff_band_fallback(shade, dark));
            EXPECT_EQ(line_background(in_use, diff_band_style(shade)), built_in)
                << diff_band_style(shade) << (dark ? " dark" : " light");
            EXPECT_EQ(hex(band[static_cast<std::size_t>(shade)]), built_in)
                << diff_band_style(shade);
        }
    }
}

TEST_F(DiffColoursTest, TheBandColoursOfASchemeAreItsBandStylesNotItsRowStyles) {
    const StyleScheme* band_scheme = scheme("vermilion-diff-test-band");
    ASSERT_NE(band_scheme, nullptr);
    // The parent sets the row colours of removed and marker; they are not the band's.
    ASSERT_EQ(hex(diff_shade_colour(band_scheme, RowShade::Removed, false)), "#123456FF");
    for (const bool dark : {false, true}) {
        const std::array<GdkRGBA, kRowShadeCount> band = diff_band_colours(band_scheme, dark);
        EXPECT_EQ(hex(band[static_cast<std::size_t>(RowShade::Removed)]), "#224466FF");
        for (const RowShade shade : {RowShade::Added, RowShade::Changed, RowShade::Filler}) {
            EXPECT_EQ(hex(band[static_cast<std::size_t>(shade)]),
                      hex(diff_band_fallback(shade, dark)))
                << diff_band_style(shade) << (dark ? " dark" : " light");
        }
        EXPECT_EQ(hex(band[static_cast<std::size_t>(RowShade::None)]), "#00000000");
        EXPECT_EQ(hex(band[static_cast<std::size_t>(RowShade::Marker)]), "#00000000");
    }
}

TEST_F(DiffColoursTest, WithoutBandStylesOrASchemeTheBandIsBuiltIn) {
    for (const bool dark : {false, true}) {
        const StyleScheme* parent = scheme(dark ? "classic-dark" : "classic");
        ASSERT_NE(parent, nullptr);
        for (const StyleScheme* from : {parent, static_cast<const StyleScheme*>(nullptr)}) {
            const std::array<GdkRGBA, kRowShadeCount> band = diff_band_colours(from, dark);
            for (const RowShade shade : kBandShades) {
                EXPECT_EQ(hex(band[static_cast<std::size_t>(shade)]),
                          hex(diff_band_fallback(shade, dark)));
            }
        }
    }
    // The real scheme has a marker row colour, but the band has none.
    const std::array<GdkRGBA, kRowShadeCount> light =
        diff_band_colours(editor_scheme(false).get(), false);
    EXPECT_EQ(hex(light[static_cast<std::size_t>(RowShade::Marker)]), "#00000000");
    EXPECT_EQ(hex(light[static_cast<std::size_t>(RowShade::None)]), "#00000000");
}

TEST_F(DiffColoursTest, TheBuiltInMarkerTextColoursAreTheChosenOnes) {
    EXPECT_EQ(hex(diff_marker_text_fallback(false)), "#505050FF");
    EXPECT_EQ(hex(diff_marker_text_fallback(true)), "#B4B4B4FF");
}

TEST_F(DiffColoursTest, TheBuiltInMarkerTextColoursEqualTheSchemeFiles) {
    for (const bool dark : {false, true}) {
        const std::shared_ptr<const StyleScheme> kept = editor_scheme(dark);
        const StyleScheme* in_use = kept.get();
        ASSERT_NE(in_use, nullptr);
        const std::string built_in = hex(diff_marker_text_fallback(dark));
        EXPECT_EQ(foreground(in_use, "vermilion:diff-marker"), built_in)
            << (dark ? "dark" : "light");
        EXPECT_EQ(hex(diff_marker_text_colour(in_use, dark)), built_in);
    }
}

TEST_F(DiffColoursTest, AMarkerStyleWithATextColourGivesItInBothModes) {
    const StyleScheme* test = scheme("vermilion-diff-test");
    ASSERT_NE(test, nullptr);
    for (const bool dark : {false, true}) {
        EXPECT_EQ(hex(diff_marker_text_colour(test, dark)), "#13579BFF");
    }
    // The band scheme has no marker style of its own: it takes its parent's.
    EXPECT_EQ(hex(diff_marker_text_colour(scheme("vermilion-diff-test-band"), false)), "#13579BFF");
}

TEST_F(DiffColoursTest, WithoutAMarkerTextColourTheTextIsBuiltIn) {
    const StyleScheme* child = scheme("vermilion-diff-test-child");
    ASSERT_NE(child, nullptr);
    ASSERT_EQ(foreground(child, "vermilion:diff-marker"), "(not set)");
    for (const bool dark : {false, true}) {
        const std::string built_in = hex(diff_marker_text_fallback(dark));
        EXPECT_EQ(hex(diff_marker_text_colour(child, dark)), built_in);
        EXPECT_EQ(hex(diff_marker_text_colour(scheme(dark ? "classic-dark" : "classic"), dark)),
                  built_in);
        EXPECT_EQ(hex(diff_marker_text_colour(nullptr, dark)), built_in);
    }
}

// How light a colour is, and the contrast of two, as WCAG has them.
double light(const GdkRGBA& colour) {
    const auto part = [](double value) {
        return value <= 0.03928 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * part(colour.red) + 0.7152 * part(colour.green) + 0.0722 * part(colour.blue);
}

double contrast(const GdkRGBA& one, const GdkRGBA& other) {
    const double a = light(one) + 0.05;
    const double b = light(other) + 0.05;
    return std::max(a, b) / std::min(a, b);
}

// One rule for both looks: a colour of the code that can be read on the page can be read on every
// row, on the current change and where a word differs. The rows still stand out from the page, and
// the current change from the other ones.
TEST_F(DiffColoursTest, TheRowsLeaveTheCodeReadable) {
    const auto parsed = [](const std::optional<std::string>& text) {
        GdkRGBA colour{};
        EXPECT_TRUE(text && gdk_rgba_parse(&colour, text->c_str()));
        return colour;
    };
    for (const bool dark : {false, true}) {
        const auto scheme = editor_scheme(dark);
        const GdkRGBA page = parsed(scheme->find("text")->background);
        const auto rows = diff_shade_colours(scheme.get(), dark);
        const auto bands = diff_band_colours(scheme.get(), dark);
        const GdkRGBA word = vermilion::ui::diff_word_colour(dark);
        const auto marked = [&word](const GdkRGBA& ground) {
            const auto mix = [&word](float over, float under) {
                return over * word.alpha + under * (1.0F - word.alpha);
            };
            return GdkRGBA{mix(word.red, ground.red), mix(word.green, ground.green),
                           mix(word.blue, ground.blue), 1.0F};
        };
        for (const RowShade shade : {RowShade::Removed, RowShade::Added, RowShade::Changed}) {
            const GdkRGBA& row = rows[static_cast<std::size_t>(shade)];
            const GdkRGBA& band = bands[static_cast<std::size_t>(shade)];
            const std::string where = hex(row) + (dark ? " dark " : " light ");
            EXPECT_GE(contrast(page, row), 1.15) << where;
            EXPECT_GE(contrast(row, band), 1.17) << where;
            EXPECT_GE(contrast(page, band), 1.35) << where;
            EXPECT_GE(contrast(row, marked(row)), 1.2) << where;
            EXPECT_GE(contrast(band, marked(band)), 1.15) << where;
            int readable = 0;
            for (const char* style :
                 {"text", "def:comment", "def:constant", "def:special-char", "def:identifier",
                  "def:statement", "def:type", "def:preprocessor", "xml:tags", "xml:attribute-name",
                  "json:keyname", "sh:variable", "latex:display-math"}) {
                const GdkRGBA letters = parsed(scheme->find(style)->foreground);
                if (contrast(letters, page) < 4.5) {
                    continue; // the scheme's own: magenta, cyan and green in the light
                }
                ++readable;
                const bool comment = std::string(style) == "def:comment";
                EXPECT_GE(contrast(letters, row), 4.5) << where << style;
                EXPECT_GE(contrast(letters, band), comment ? 4.5 : 3.5) << where << style;
                EXPECT_GE(contrast(letters, marked(row)), comment ? 4.5 : 3.0) << where << style;
                EXPECT_GE(contrast(letters, marked(band)), comment ? 4.5 : 3.0) << where << style;
            }
            EXPECT_GE(readable, 6) << where;
        }
    }
}

} // namespace
