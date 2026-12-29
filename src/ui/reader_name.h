// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The name by which a screen reader calls a control that no label names, or a wrong one.

#pragma once

#include <gtk/gtk.h>

#include <cstddef>
#include <string>

namespace vermilion::ui {

inline void set_reader_name(GtkWidget* widget, const std::string& name) {
    gtk_accessible_update_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   name.c_str(), -1);
}

// A check box, floating, with an access letter in its text. GTK 4.14 gives a screen reader the text
// with the underscore that marks the letter: "Match _case".
inline GtkWidget* check_box(const char* text) {
    GtkWidget* box = gtk_check_button_new_with_mnemonic(text);
    std::string name = text;
    const std::size_t mark = name.find('_');
    if (mark != std::string::npos) {
        name.erase(mark, 1);
    }
    set_reader_name(box, name);
    return box;
}

} // namespace vermilion::ui
