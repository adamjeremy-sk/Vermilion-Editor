// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// A content provider of GDK's that writes the text when it is asked for. It writes by itself: GTK
// 4.14's own writer lets go of a converting stream in the main loop, which on X11 waits there for
// that same loop, for ever, when a text of more than 256 KB is pasted elsewhere.

#include "ui/text_content.h"

#include <string>
#include <utility>

namespace {

constexpr const char* kUtf8 = "text/plain;charset=utf-8";
constexpr const char* kPlain = "text/plain"; // ASCII, as GTK has it

struct Held {
    vermilion::TextState text;
    std::vector<vermilion::PlaceRange> parts;
};

std::string all_of(const Held& held) {
    std::string all;
    for (const vermilion::PlaceRange& part : held.parts) {
        all += held.text.piece(part.from, part.to);
    }
    return all;
}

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

// The stream is GDK's, which closes it when this has ended.
static void write_async(GdkContentProvider* self, const char* mime_type, GOutputStream* stream,
                        int priority, GCancellable* cancellable, GAsyncReadyCallback done,
                        gpointer data) {
    GTask* task = g_task_new(self, cancellable, done, data);
    g_task_set_priority(task, priority);
    auto* text = new std::string(all_of(*VERMILION_TEXT_CONTENT(self)->held));
    if (g_strcmp0(mime_type, kPlain) == 0) {
        gsize length = 0;
        char* plain = g_convert_with_fallback(text->data(), static_cast<gssize>(text->size()),
                                              "ASCII", "UTF-8", nullptr, nullptr, &length, nullptr);
        if (plain != nullptr) {
            text->assign(plain, length);
        }
        g_free(plain);
    }
    g_task_set_task_data(task, text, [](gpointer held) { delete static_cast<std::string*>(held); });
    g_output_stream_write_all_async(
        stream, text->data(), text->size(), priority, cancellable,
        [](GObject* to, GAsyncResult* result, gpointer of) {
            GError* error = nullptr;
            GTask* ended = G_TASK(of);
            if (g_output_stream_write_all_finish(G_OUTPUT_STREAM(to), result, nullptr, &error) !=
                FALSE) {
                g_task_return_boolean(ended, TRUE);
            } else {
                g_task_return_error(ended, error);
            }
            g_object_unref(ended);
        },
        task);
}

static void vermilion_text_content_class_init(VermilionTextContentClass* klass) {
    G_OBJECT_CLASS(klass)->finalize = [](GObject* object) {
        delete VERMILION_TEXT_CONTENT(object)->held;
        G_OBJECT_CLASS(vermilion_text_content_parent_class)->finalize(object);
    };
    GdkContentProviderClass* content = GDK_CONTENT_PROVIDER_CLASS(klass);
    content->ref_formats = [](GdkContentProvider*) {
        GdkContentFormatsBuilder* builder = gdk_content_formats_builder_new();
        gdk_content_formats_builder_add_gtype(builder, G_TYPE_STRING);
        gdk_content_formats_builder_add_mime_type(builder, kUtf8);
        gdk_content_formats_builder_add_mime_type(builder, kPlain);
        return gdk_content_formats_builder_free_to_formats(builder);
    };
    content->write_mime_type_async = write_async;
    content->write_mime_type_finish = [](GdkContentProvider*, GAsyncResult* result,
                                         GError** error) -> gboolean {
        return g_task_propagate_boolean(G_TASK(result), error);
    };
    content->get_value = [](GdkContentProvider* self, GValue* value, GError** error) -> gboolean {
        if (!G_VALUE_HOLDS_STRING(value)) {
            return GDK_CONTENT_PROVIDER_CLASS(vermilion_text_content_parent_class)
                ->get_value(self, value, error);
        }
        g_value_set_string(value, all_of(*VERMILION_TEXT_CONTENT(self)->held).c_str());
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
