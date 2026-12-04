// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The Editor tab: builds its drop-down and two check boxes and maps them to the settings.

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
    column_ = settings_column(); // floating; the notebook of the window takes it over
    const char* const widths[] = {"4 spaces", "8 spaces", nullptr};
    dropdown_ = gtk_drop_down_new_from_strings(widths); // floating; the row takes it over
    gtk_box_append(GTK_BOX(column_), settings_row("_Tab width:", dropdown_));
    GtkWidget* note = gtk_label_new("The Tab key inserts this many spaces."); // floating
    gtk_label_set_xalign(GTK_LABEL(note), 0.0F);
    gtk_box_append(GTK_BOX(column_), note);
    auto_indent_ = gtk_check_button_new_with_mnemonic(
        "Auto-_indent new lines"); // floating; column_ takes it over
    gtk_box_append(GTK_BOX(column_), auto_indent_);
    GtkWidget* indent_note =
        gtk_label_new("Shift+Enter starts a new line without indentation."); // floating
    gtk_label_set_xalign(GTK_LABEL(indent_note), 0.0F);
    gtk_box_append(GTK_BOX(column_), indent_note);
    brackets_ = gtk_check_button_new_with_mnemonic(
        "Highlight _matching brackets"); // floating; column_ takes it over
    gtk_box_append(GTK_BOX(column_), brackets_);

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
