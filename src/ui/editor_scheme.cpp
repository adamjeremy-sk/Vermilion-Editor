// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Reads the editor's two schemes from the program's resources and turns them into CSS.

#include "ui/editor_scheme.h"

#include <set>

#include "gtkx/object_ptr.h"
#include "gtkx/string.h"
#include "ui/languages.h"

namespace vermilion::ui {

namespace {

constexpr char kFolder[] = "/io/github/adamjeremy_sk/Vermilion/schemes/";
constexpr char kNothing[] = "<style-scheme id=\"nothing\"/>";

std::shared_ptr<const StyleScheme> read_scheme(const std::string& file,
                                               std::shared_ptr<const StyleScheme> parent) {
    register_colour_resources();
    const std::unique_ptr<GBytes, decltype(&g_bytes_unref)> bytes(
        g_resources_lookup_data((kFolder + file).c_str(), G_RESOURCE_LOOKUP_FLAGS_NONE, nullptr),
        &g_bytes_unref);
    gsize size = 0;
    const char* data =
        bytes ? static_cast<const char*>(g_bytes_get_data(bytes.get(), &size)) : nullptr;
    auto scheme = StyleScheme::read(data != nullptr ? std::string_view(data, size) : "", parent);
    if (!scheme.is_ok()) {
        g_warning("Vermilion: the colour scheme %s: %s", file.c_str(),
                  scheme.error().message.c_str());
        return parent != nullptr ? parent : StyleScheme::read(kNothing, nullptr).value();
    }
    return scheme.value();
}

std::string rgba_text(const GdkRGBA& colour) {
    return gtkx::take_string(gdk_rgba_to_string(&colour));
}

bool parse(const std::optional<std::string>& text, GdkRGBA* colour) {
    return text.has_value() && gdk_rgba_parse(colour, text->c_str()) != FALSE;
}

// The rule that gives `selector` the two colours of a style, or nothing.
std::string rule(const std::string& selector, const TextStyle* style) {
    GdkRGBA colour{};
    std::string inside;
    if (style != nullptr && parse(style->background, &colour)) {
        inside += "background-color: " + rgba_text(colour) + "; ";
    }
    if (style != nullptr && parse(style->foreground, &colour)) {
        inside += "color: " + rgba_text(colour) + "; ";
    }
    return inside.empty() ? std::string() : selector + " { " + inside + "}\n";
}

} // namespace

std::shared_ptr<const StyleScheme> editor_scheme(bool dark) {
    static const auto light_scheme =
        read_scheme("vermilion-classic.xml", read_scheme("classic.xml", nullptr));
    static const auto dark_scheme =
        read_scheme("vermilion-classic-dark.xml", read_scheme("classic-dark.xml", nullptr));
    return dark ? dark_scheme : light_scheme;
}

GdkRGBA scheme_colour(const StyleScheme* scheme, const char* name,
                      std::optional<std::string> TextStyle::*which, const GdkRGBA& fallback) {
    const TextStyle* style = scheme != nullptr && name != nullptr ? scheme->find(name) : nullptr;
    GdkRGBA colour{};
    return style != nullptr && parse(style->*which, &colour) ? colour : fallback;
}

std::string scheme_class(const StyleScheme& scheme) {
    return "vm-scheme-" + scheme.id();
}

std::string scheme_css(const StyleScheme& scheme) {
    const std::string view = "textview." + scheme_class(scheme);
    const TextStyle* text = scheme.find("text");
    const TextStyle* selected = scheme.find("selection");
    const TextStyle* unfocused = scheme.find("selection-unfocused");
    std::string css = rule(view, text) + rule(view + " text", text) +
                      rule(view + ":focus text selection", selected) +
                      rule(view + " text selection", unfocused != nullptr ? unfocused : selected) +
                      rule(view + " border gutter", scheme.find("line-numbers")) +
                      rule(view + " > gutter", scheme.find("line-numbers")); // our own view's
    GdkRGBA cursor{};
    const TextStyle* style = scheme.find("cursor");
    if (style != nullptr && parse(style->foreground, &cursor)) {
        css += view + " { caret-color: " + rgba_text(cursor) + "; ";
        cursor.alpha *= 0.5F; // in a text of both directions the second place of the cursor
        css += "-gtk-secondary-caret-color: " + rgba_text(cursor) + "; }\n";
    }
    return css;
}

void set_scheme_class(GtkWidget* view, const StyleScheme* before, const StyleScheme& scheme) {
    // Below the program's own style sheets, above those of the desktop.
    constexpr guint kPriority = GTK_STYLE_PROVIDER_PRIORITY_APPLICATION - 2;
    static std::set<std::string> known;
    if (known.insert(scheme.id()).second) {
        const auto provider = gtkx::ObjectPtr<GtkCssProvider>::adopt(gtk_css_provider_new());
        gtk_css_provider_load_from_string(provider.get(), scheme_css(scheme).c_str());
        gtk_style_context_add_provider_for_display(gtk_widget_get_display(view),
                                                   GTK_STYLE_PROVIDER(provider.get()), kPriority);
    }
    if (before != nullptr) {
        gtk_widget_remove_css_class(view, scheme_class(*before).c_str());
    }
    gtk_widget_add_css_class(view, scheme_class(scheme).c_str());
}

} // namespace vermilion::ui
