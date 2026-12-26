// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Lays out the Statistics window and fills in its numbers.

#include "ui/statistics_window.h"

#include <utility>

#include "core/count_text.h"
#include "core/translate.h"

namespace vermilion::ui {

namespace {

constexpr int kMargin = 12;
constexpr int kNameWidthChars = 40;
constexpr int kNumberWidthChars = 12;

GtkWidget* cell(GtkGrid* grid, const char* text, float align, int column, int row) {
    GtkWidget* label = gtk_label_new(text); // floating; the grid takes it over
    gtk_label_set_xalign(GTK_LABEL(label), align);
    gtk_grid_attach(grid, label, column, row, 1, 1);
    return label;
}

std::array<std::uint64_t, 3> numbers_of(const TextCount& count) {
    return {count.words, count.characters, count.lines};
}

} // namespace

StatisticsWindow::StatisticsWindow(GtkWindow* parent, std::function<void()> closed)
    : closed_(std::move(closed)), window_(GTK_WINDOW(gtk_window_new())) {
    build(parent);
    signals_.push_back(gtkx::connect<gboolean(GtkWindow*)>(window_, "close-request",
                                                           [this](GtkWindow*) -> gboolean {
                                                               close();
                                                               return TRUE;
                                                           }));
    GtkEventController* keys = gtk_event_controller_key_new(); // the window takes it over
    signals_.push_back(
        gtkx::connect<gboolean(GtkEventControllerKey*, guint, guint, GdkModifierType)>(
            keys, "key-pressed",
            [this](GtkEventControllerKey*, guint key, guint, GdkModifierType) -> gboolean {
                if (key != GDK_KEY_Escape) {
                    return FALSE;
                }
                close();
                return TRUE;
            }));
    gtk_widget_add_controller(GTK_WIDGET(window_), keys);
}

void StatisticsWindow::build(GtkWindow* parent) {
    gtk_window_set_title(window_, tr("Statistics"));
    gtk_window_set_transient_for(window_, parent);
    gtk_window_set_destroy_with_parent(window_, TRUE);
    gtk_window_set_resizable(window_, FALSE);
    gtk_widget_add_css_class(GTK_WIDGET(window_), "vm-main");
    GtkWidget* grid = gtk_grid_new(); // floating; the window takes it over
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 18);
    gtk_widget_set_margin_top(grid, kMargin);
    gtk_widget_set_margin_bottom(grid, kMargin);
    gtk_widget_set_margin_start(grid, kMargin);
    gtk_widget_set_margin_end(grid, kMargin);
    name_ = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(name_), 0.0F);
    gtk_label_set_ellipsize(GTK_LABEL(name_), PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_max_width_chars(GTK_LABEL(name_), kNameWidthChars);
    gtk_grid_attach(GTK_GRID(grid), name_, 0, 0, 3, 1);
    cell(GTK_GRID(grid), tr("Document"), 1.0F, 1, 1);
    cell(GTK_GRID(grid), tr("Selection"), 1.0F, 2, 1);
    const std::array<const char*, 3> names = {tr("Words"), tr("Characters"), tr("Lines")};
    for (std::size_t i = 0; i < names.size(); ++i) {
        const int row = static_cast<int>(i) + 2;
        cell(GTK_GRID(grid), names[i], 0.0F, 0, row);
        document_[i] = cell(GTK_GRID(grid), "", 1.0F, 1, row);
        selection_[i] = cell(GTK_GRID(grid), "", 1.0F, 2, row);
        for (GtkWidget* number : {document_[i], selection_[i]}) {
            gtk_label_set_width_chars(GTK_LABEL(number), kNumberWidthChars);
            gtk_label_set_selectable(GTK_LABEL(number), TRUE);
            gtk_widget_set_focusable(number, FALSE);
        }
    }
    GtkWidget* button = gtk_button_new_with_mnemonic(tr("_Close")); // floating; the grid has it
    gtk_widget_set_halign(button, GTK_ALIGN_END);
    gtk_grid_attach(GTK_GRID(grid), button, 0, 5, 3, 1);
    signals_.push_back(
        gtkx::connect<void(GtkButton*)>(button, "clicked", [this](GtkButton*) { close(); }));
    gtk_window_set_child(window_, grid);
    gtk_window_set_default_widget(window_, button);
}

bool StatisticsWindow::is_open() const {
    return gtk_widget_get_visible(GTK_WIDGET(window_)) != FALSE;
}

void StatisticsWindow::open() {
    gtk_window_present(window_);
}

void StatisticsWindow::close() {
    if (!is_open()) {
        return;
    }
    gtk_widget_set_visible(GTK_WIDGET(window_), FALSE);
    if (closed_) {
        closed_();
    }
}

void StatisticsWindow::show(const std::string& name, const std::optional<TextCount>& document,
                            const std::optional<TextCount>& selection) {
    gtk_label_set_text(GTK_LABEL(name_), name.empty() ? tr("No document") : name.c_str());
    for (std::size_t i = 0; i < document_.size(); ++i) {
        const std::string all = document ? with_commas(numbers_of(*document)[i])
                                         : std::string(name.empty() ? "" : "\u2026");
        const std::string part = selection ? with_commas(numbers_of(*selection)[i]) : std::string();
        gtk_label_set_text(GTK_LABEL(document_[i]), all.c_str());
        gtk_label_set_text(GTK_LABEL(selection_[i]), part.c_str());
    }
}

} // namespace vermilion::ui
