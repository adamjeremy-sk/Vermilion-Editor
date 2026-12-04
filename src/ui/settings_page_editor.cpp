// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The Editor tab: lays out its drop-down and two check boxes and maps them to the settings.

#include "ui/settings_page_editor.h"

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
    const char* const widths[] = {"4 spaces", "8 spaces", nullptr};
    dropdown_ = gtk_drop_down_new_from_strings(widths); // floating; the grid takes it over
    add_row(GTK_GRID(grid_), settings_label("_Tab width:", dropdown_), dropdown_);
    auto_indent_ = gtk_check_button_new_with_mnemonic(
        "Auto-_indent new lines"); // floating; the grid takes it over
    settings_grid_wide_row(GTK_GRID(grid_), auto_indent_);
    brackets_ = gtk_check_button_new_with_mnemonic(
        "Highlight _matching brackets"); // floating; the grid takes it over
    settings_grid_wide_row(GTK_GRID(grid_), brackets_);

    signals_.push_back(gtkx::connect<void(GObject*, GParamSpec*)>(
        dropdown_, "notify::selected", [this](GObject*, GParamSpec*) { notify_changed(); }));
    signals_.push_back(gtkx::connect<void(GtkCheckButton*)>(
        auto_indent_, "toggled", [this](GtkCheckButton*) { notify_changed(); }));
    signals_.push_back(gtkx::connect<void(GtkCheckButton*)>(
        brackets_, "toggled", [this](GtkCheckButton*) { notify_changed(); }));
}

void EditorSettingsPage::show_settings(const EditorSettings& settings) {
    gtk_drop_down_set_selected(GTK_DROP_DOWN(dropdown_), tab_width_index(settings.tab_width));
    gtk_check_button_set_active(GTK_CHECK_BUTTON(auto_indent_), settings.auto_indent);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(brackets_), settings.highlight_matching_brackets);
}

void EditorSettingsPage::store(EditorSettings& settings) const {
    settings.tab_width = tab_width_at(gtk_drop_down_get_selected(GTK_DROP_DOWN(dropdown_)));
    settings.auto_indent = gtk_check_button_get_active(GTK_CHECK_BUTTON(auto_indent_)) != FALSE;
    settings.highlight_matching_brackets =
        gtk_check_button_get_active(GTK_CHECK_BUTTON(brackets_)) != FALSE;
}

} // namespace vermilion::ui
