// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The Editor tab: lays out its drop-downs and check boxes and maps them to the settings.

#include "ui/settings_page_editor.h"

#include <algorithm>

#include "core/translate.h"
#include "ui/reader_name.h"
#include "ui/settings_page_layout.h"

namespace vermilion::ui {

unsigned EditorSettingsPage::tab_width_index(int width) {
    return width == 8 ? 1U : 0U;
}

int EditorSettingsPage::tab_width_at(unsigned index) {
    return index == 1 ? 8 : 4;
}

EditorSettingsPage::EditorSettingsPage() {
    grid_ = settings_grid(); // floating; the window's notebook takes it over
    const char* const styles[] = {tr("Spaces"), tr("Tabs"), nullptr};
    const char* const widths[] = {"4", "8", nullptr};
    indent_with_ = gtk_drop_down_new_from_strings(styles); // floating, as all of the row
    dropdown_ = gtk_drop_down_new_from_strings(widths);
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, kSettingsSpacing);
    gtk_box_append(GTK_BOX(row), indent_with_);
    gtk_box_append(GTK_BOX(row), settings_label(tr("_Tab width:"), dropdown_));
    gtk_box_append(GTK_BOX(row), dropdown_);
    add_row(GTK_GRID(grid_), settings_label(tr("Indent _with:"), indent_with_), row);
    auto_indent_ =
        gtk_check_button_new_with_mnemonic(tr("Auto-_indent")); // floating; the grid takes it over
    settings_grid_wide_row(GTK_GRID(grid_), auto_indent_);
    brackets_ = gtk_check_button_new_with_mnemonic(
        tr("_Matching brackets")); // floating; the grid takes it over
    settings_grid_wide_row(GTK_GRID(grid_), brackets_);
    lens_ = gtk_check_button_new_with_mnemonic(tr("Scope le_ns")); // floating; the grid takes both
    const char* const bands[] = {tr("Soft"), tr("Medium"), tr("Strong"), nullptr};
    lens_band_ = gtk_drop_down_new_from_strings(bands);
    set_reader_name(lens_band_, tr("Lens strength")); // the box beside it says it to the eye
    add_row(GTK_GRID(grid_), lens_, lens_band_);
    g_object_bind_property(lens_, "active", lens_band_, "sensitive", G_BINDING_SYNC_CREATE);
    personal_languages_ = gtk_check_button_new_with_mnemonic(
        tr("Personal language _files")); // floating; the grid takes it over
    settings_grid_wide_row(GTK_GRID(grid_), personal_languages_);

    for (GtkWidget* dropdown : {dropdown_, indent_with_, lens_band_}) {
        signals_.push_back(gtkx::connect<void(GObject*, GParamSpec*)>(
            dropdown, "notify::selected", [this](GObject*, GParamSpec*) { notify_changed(); }));
    }
    for (GtkWidget* check : {auto_indent_, brackets_, lens_, personal_languages_}) {
        signals_.push_back(gtkx::connect<void(GtkCheckButton*)>(
            check, "toggled", [this](GtkCheckButton*) { notify_changed(); }));
    }
}

void EditorSettingsPage::show_settings(const EditorSettings& settings) {
    gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown_), tab_width_index(settings.tab_width));
    gtk_drop_down_set_selected(GTK_DROP_DOWN(indent_with_),
                               settings.indent_with == IndentStyle::Tabs ? 1U : 0U);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(auto_indent_), settings.auto_indent);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(brackets_), settings.highlight_matching_brackets);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(lens_), settings.scope_lens);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(lens_band_),
                               static_cast<guint>(settings.scope_lens_band));
    gtk_check_button_set_active(GTK_CHECK_BUTTON(personal_languages_), settings.personal_languages);
}

void EditorSettingsPage::store(EditorSettings& settings) const {
    settings.tab_width = tab_width_at(gtk_drop_down_get_selected(GTK_DROP_DOWN(dropdown_)));
    settings.indent_with = gtk_drop_down_get_selected(GTK_DROP_DOWN(indent_with_)) == 1
                               ? IndentStyle::Tabs
                               : IndentStyle::Spaces;
    settings.auto_indent = gtk_check_button_get_active(GTK_CHECK_BUTTON(auto_indent_)) != FALSE;
    settings.highlight_matching_brackets =
        gtk_check_button_get_active(GTK_CHECK_BUTTON(brackets_)) != FALSE;
    settings.scope_lens = gtk_check_button_get_active(GTK_CHECK_BUTTON(lens_)) != FALSE;
    settings.scope_lens_band =
        static_cast<LensBand>(std::min(gtk_drop_down_get_selected(GTK_DROP_DOWN(lens_band_)), 2U));
    settings.personal_languages =
        gtk_check_button_get_active(GTK_CHECK_BUTTON(personal_languages_)) != FALSE;
}

} // namespace vermilion::ui
