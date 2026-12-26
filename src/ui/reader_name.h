// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The name by which a screen reader calls a control that no label names.

#pragma once

#include <gtk/gtk.h>

#include <string>

namespace vermilion::ui {

inline void set_reader_name(GtkWidget* widget, const std::string& name) {
    gtk_accessible_update_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   name.c_str(), -1);
}

} // namespace vermilion::ui
