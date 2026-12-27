// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// parse_markup() over GLib's GMarkup.

#include "core/markup.h"

#include <glib.h>

#include <memory>

namespace vermilion {

namespace {

constexpr std::size_t kDeepest = 100;

struct Reading {
    MarkupNode root;
    std::vector<MarkupNode*> open; // from the root to the element that is being read
    std::vector<bool> piece_ended; // whether the text of each open element is complete
};

void end_piece(Reading* reading) {
    if (!reading->open.empty() && !reading->open.back()->text.empty()) {
        reading->piece_ended.back() = true;
    }
}

void on_start(GMarkupParseContext* /*context*/, const char* name, const char** names,
              const char** values, void* data, GError** error) {
    auto* reading = static_cast<Reading*>(data);
    if (reading->open.size() >= kDeepest) {
        g_set_error_literal(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
                            "elements are too deep inside each other");
        return;
    }
    if (reading->open.empty() && !reading->root.name.empty()) {
        g_set_error_literal(error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT,
                            "there is a second element beside the first");
        return;
    }
    MarkupNode node;
    node.name = name;
    for (std::size_t i = 0; names[i] != nullptr; ++i) {
        node.attributes.emplace_back(names[i], values[i]);
    }
    end_piece(reading);
    MarkupNode* place = &reading->root;
    if (reading->open.empty()) {
        reading->root = std::move(node);
    } else {
        // Only the last open element gets children, so the addresses of the others hold.
        place = &reading->open.back()->children.emplace_back(std::move(node));
    }
    reading->open.push_back(place);
    reading->piece_ended.push_back(false);
}

void on_end(GMarkupParseContext* /*context*/, const char* /*name*/, void* data,
            GError** /*error*/) {
    auto* reading = static_cast<Reading*>(data);
    reading->open.pop_back();
    reading->piece_ended.pop_back();
}

void on_text(GMarkupParseContext* /*context*/, const char* text, gsize size, void* data,
             GError** /*error*/) {
    auto* reading = static_cast<Reading*>(data);
    const std::string_view piece(text, size);
    if (reading->open.empty() || reading->piece_ended.back() ||
        piece.find_first_not_of(" \t\r\n") == std::string_view::npos) {
        return;
    }
    reading->open.back()->text.append(piece);
}

void on_other(GMarkupParseContext* /*context*/, const char* /*text*/, gsize /*size*/, void* data,
              GError** /*error*/) {
    end_piece(static_cast<Reading*>(data)); // a comment, for example
}

} // namespace

const std::string* MarkupNode::attribute(std::string_view name) const {
    for (const auto& [key, value] : attributes) {
        if (key == name) {
            return &value;
        }
    }
    return nullptr;
}

Result<MarkupNode> parse_markup(std::string_view text) {
    const GMarkupParser parser = {on_start, on_end, on_text, on_other, nullptr};
    Reading reading;
    const std::unique_ptr<GMarkupParseContext, decltype(&g_markup_parse_context_free)> context(
        g_markup_parse_context_new(&parser, G_MARKUP_TREAT_CDATA_AS_TEXT, &reading, nullptr),
        &g_markup_parse_context_free);
    g_autoptr(GError) error = nullptr;
    if (g_markup_parse_context_parse(context.get(), text.data(), static_cast<gssize>(text.size()),
                                     &error) == FALSE ||
        g_markup_parse_context_end_parse(context.get(), &error) == FALSE) {
        return Result<MarkupNode>::err(Error{error->message});
    }
    return Result<MarkupNode>::ok(std::move(reading.root));
}

} // namespace vermilion
