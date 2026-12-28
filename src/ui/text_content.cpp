// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A content provider of GDK's that writes the text when it is asked for.

#include "ui/text_content.h"

#include <string>
#include <utility>

namespace {

struct Held {
    vermilion::TextState text;
    std::vector<vermilion::PlaceRange> parts;
};

} // namespace

G_BEGIN_DECLS
#define VERMILION_TYPE_TEXT_CONTENT (vermilion_text_content_get_type())
G_DECLARE_FINAL_TYPE(VermilionTextContent, vermilion_text_content, VERMILION, TEXT_CONTENT,
                     GdkContentProvider)
G_END_DECLS

struct _VermilionTextContent {
    GdkContentProvider parent;
    Held* held;
};

G_DEFINE_FINAL_TYPE(VermilionTextContent, vermilion_text_content, GDK_TYPE_CONTENT_PROVIDER)

static void vermilion_text_content_class_init(VermilionTextContentClass* klass) {
    G_OBJECT_CLASS(klass)->finalize = [](GObject* object) {
        delete VERMILION_TEXT_CONTENT(object)->held;
        G_OBJECT_CLASS(vermilion_text_content_parent_class)->finalize(object);
    };
    GdkContentProviderClass* content = GDK_CONTENT_PROVIDER_CLASS(klass);
    content->ref_formats = [](GdkContentProvider*) {
        return gdk_content_formats_new_for_gtype(G_TYPE_STRING);
    };
    content->get_value = [](GdkContentProvider* self, GValue* value, GError** error) -> gboolean {
        if (!G_VALUE_HOLDS_STRING(value)) {
            return GDK_CONTENT_PROVIDER_CLASS(vermilion_text_content_parent_class)
                ->get_value(self, value, error);
        }
        const Held& held = *VERMILION_TEXT_CONTENT(self)->held;
        std::string all;
        for (const vermilion::PlaceRange& part : held.parts) {
            all += held.text.piece(part.from, part.to);
        }
        g_value_set_string(value, all.c_str());
        return TRUE;
    };
}

static void vermilion_text_content_init(VermilionTextContent* self) {
    self->held = new Held;
}

namespace vermilion::ui {

gtkx::ObjectPtr<GdkContentProvider> text_content(TextState text, std::vector<PlaceRange> parts) {
    auto* content = VERMILION_TEXT_CONTENT(g_object_new(VERMILION_TYPE_TEXT_CONTENT, nullptr));
    *content->held = {std::move(text), std::move(parts)};
    return gtkx::ObjectPtr<GdkContentProvider>::adopt(GDK_CONTENT_PROVIDER(content));
}

} // namespace vermilion::ui
