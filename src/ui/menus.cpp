// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// menus.ui read from the resources, its translation domain set before it is parsed.

#include "ui/menus.h"

#include "core/translate.h"

namespace vermilion::ui {

namespace {

constexpr const char* kMenuResource = "/io/github/adamjeremy_sk/Vermilion/menus.ui";

} // namespace

gtkx::ObjectPtr<GtkBuilder> build_menus() {
    auto builder = gtkx::ObjectPtr<GtkBuilder>::adopt(gtk_builder_new());
    gtk_builder_set_translation_domain(builder.get(), translation_domain());
    g_autoptr(GError) error = nullptr;
    if (!gtk_builder_add_from_resource(builder.get(), kMenuResource, &error)) {
        g_error("menus.ui is not in the program: %s", error->message); // as GTK's own reader does
    }
    return builder;
}

} // namespace vermilion::ui
