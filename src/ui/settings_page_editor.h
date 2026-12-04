// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The Editor tab of the Settings window: the width of a tab, auto-indent and bracket shading.

#pragma once

#include <gtk/gtk.h>

#include <vector>

#include "core/editor_settings.h"
#include "ui/gtkx/signal.h"
#include "ui/settings_page.h"

namespace vermilion::ui {

// The fields tab_width, auto_indent and highlight_matching_brackets of EditorSettings, in this
// order: a drop-down with "4 spaces" and "8 spaces" (the Tab key inserts that many spaces, M2.5
// design) and its note; the check box "Auto-indent new lines" and a note that Shift+Enter starts a
// new line without indentation; the check box "Highlight matching brackets" (M2.8).
class EditorSettingsPage : public SettingsPage {
public:
    EditorSettingsPage();

    GtkWidget* widget() const override { return column_; }
    void store(EditorSettings& settings) const override;

    // Where each width stands in the drop-down: 4 is 0 and 8 is 1; any other width gives 0.
    static unsigned tab_width_index(int width);
    // The inverse: 1 gives 8; any other index gives 4.
    static int tab_width_at(unsigned index);

    // The controls (borrowed), for the tests.
    GtkWidget* tab_width_dropdown() const { return dropdown_; }
    GtkWidget* auto_indent_check() const { return auto_indent_; }
    GtkWidget* brackets_check() const { return brackets_; }

protected:
    void show_settings(const EditorSettings& settings) override;

private:
    GtkWidget* column_ = nullptr; // the widgets are borrowed; the page's widget owns them
    GtkWidget* dropdown_ = nullptr;
    GtkWidget* auto_indent_ = nullptr;
    GtkWidget* brackets_ = nullptr;
    std::vector<gtkx::SignalConnection> signals_;
};

} // namespace vermilion::ui
