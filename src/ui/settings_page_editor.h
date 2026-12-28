// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The Editor tab of the Settings window: how code is indented and shown.

#pragma once

#include <gtk/gtk.h>

#include <vector>

#include "core/editor_settings.h"
#include "gtkx/signal.h"
#include "ui/settings_page.h"

namespace vermilion::ui {

// In one row "Indent with:" with "Spaces" and "Tabs" (what the Tab key types in a text that is not
// indented yet) and "Tab width:" with "4" and "8". Then the check boxes "Auto-indent", "Matching
// brackets", "Scope lens" (scope_lens) with how strong its band is, greyed out while it is off, and
// "Personal language files" (personal_languages). No notes and short labels: the manual says what
// they do.
class EditorSettingsPage : public SettingsPage {
public:
    EditorSettingsPage();

    GtkWidget* widget() const override { return grid_; }
    void store(EditorSettings& settings) const override;

    // Where each width stands in the drop-down: 4 is 0 and 8 is 1; any other width gives 0.
    static unsigned tab_width_index(int width);
    // The inverse: 1 gives 8; any other index gives 4.
    static int tab_width_at(unsigned index);

    // The controls (borrowed), for the tests.
    GtkWidget* tab_width_dropdown() const { return dropdown_; }
    GtkWidget* indent_with_dropdown() const { return indent_with_; }
    GtkWidget* auto_indent_check() const { return auto_indent_; }
    GtkWidget* brackets_check() const { return brackets_; }
    GtkWidget* lens_check() const { return lens_; }
    GtkWidget* lens_band_dropdown() const { return lens_band_; }
    GtkWidget* personal_languages_check() const { return personal_languages_; }

protected:
    void show_settings(const EditorSettings& settings) override;

private:
    GtkWidget* grid_ = nullptr; // the widgets are borrowed; the page's widget owns them
    GtkWidget* dropdown_ = nullptr;
    GtkWidget* indent_with_ = nullptr;
    GtkWidget* auto_indent_ = nullptr;
    GtkWidget* brackets_ = nullptr;
    GtkWidget* lens_ = nullptr;
    GtkWidget* lens_band_ = nullptr;
    GtkWidget* personal_languages_ = nullptr;
    std::vector<gtkx::SignalConnection> signals_;
};

} // namespace vermilion::ui
