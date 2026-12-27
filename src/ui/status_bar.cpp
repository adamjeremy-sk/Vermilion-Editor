// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Builds the status bar panels and shows the active document's position, format and mode in them.

#include "ui/status_bar.h"

#include <algorithm>
#include <utility>

#include "core/count_text.h"
#include "core/shown_name.h"
#include "core/translate.h"
#include "gtkx/object_ptr.h"
#include "ui/menus.h"

namespace vermilion::ui {

namespace {

// Appends a label with the given style class to bar; the bar owns it, the pointer is borrowed.
GtkWidget* add_panel(GtkWidget* bar, const char* css_class) {
    GtkWidget* label = gtk_label_new("");
    gtk_widget_add_css_class(label, css_class);
    gtk_box_append(GTK_BOX(bar), label);
    return label;
}

// Appends a menu button that opens the menu named menu_id from the menus resource; the bar owns it.
GtkWidget* add_menu_panel(GtkWidget* bar, const char* menu_id) {
    GtkWidget* button = gtk_menu_button_new(); // floating; gtk_box_append takes it
    gtk_widget_add_css_class(button, "vm-status-panel");
    gtk_menu_button_set_direction(GTK_MENU_BUTTON(button), GTK_ARROW_UP);
    auto builder = build_menus();
    GObject* menu = gtk_builder_get_object(builder.get(), menu_id); // borrowed
    if (menu != nullptr) {
        gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(button), G_MENU_MODEL(menu));
    }
    gtk_box_append(GTK_BOX(bar), button);
    return button;
}

void set_text(GtkWidget* label, const std::string& text) {
    gtk_label_set_text(GTK_LABEL(label), text.c_str());
}

// GTK builds the button's content anew for every label it is given, and this comes with every move
// of the cursor.
void set_button_text(GtkWidget* button, const std::string& text) {
    if (g_strcmp0(gtk_menu_button_get_label(GTK_MENU_BUTTON(button)), text.c_str()) != 0) {
        gtk_menu_button_set_label(GTK_MENU_BUTTON(button), text.c_str());
    }
}

} // namespace

// Floating box from _new; adopt_floating sinks it, so this object keeps it (and its labels) alive.
StatusBar::StatusBar()
    : box_(gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2))) {
    gtk_widget_add_css_class(box_.get(), "vm-statusbar");
    message_ = add_panel(box_.get(), "vm-status-message");
    gtk_label_set_text(GTK_LABEL(message_), tr("Ready"));
    gtk_label_set_xalign(GTK_LABEL(message_), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(message_), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(message_, TRUE);
    counts_ = gtk_menu_button_new(); // floating; the box takes it over, and it the popover
    gtk_widget_add_css_class(counts_, "vm-status-panel");
    gtk_menu_button_set_direction(GTK_MENU_BUTTON(counts_), GTK_ARROW_UP);
    counts_more_ = gtk_label_new("");
    gtk_label_set_selectable(GTK_LABEL(counts_more_), TRUE);
    GtkWidget* popover = gtk_popover_new();
    gtk_popover_set_child(GTK_POPOVER(popover), counts_more_);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(counts_), popover);
    gtk_widget_set_visible(counts_, FALSE);
    gtk_box_append(GTK_BOX(box_.get()), counts_);
    language_ = add_panel(box_.get(), "vm-status-panel");
    tab_width_ = add_panel(box_.get(), "vm-status-panel");
    encoding_ = add_menu_panel(box_.get(), "encoding-menu");
    line_ending_ = add_menu_panel(box_.get(), "line-ending-menu");
    position_ = add_panel(box_.get(), "vm-status-panel");
    mode_ = add_panel(box_.get(), "vm-status-panel");
    show_no_document();
}

void StatusBar::show_document(const CursorStatus& status) {
    set_text(language_, status.language);
    set_text(tab_width_, fill(status.tabs ? tr("Tabs: {count}") : tr("Spaces: {count}"),
                              {{"count", std::to_string(status.tab_width)}}));
    set_button_text(encoding_, status.encoding);
    set_button_text(line_ending_, status.line_ending);
    set_text(position_,
             // Translators: line and column, as short as can be: there is little room.
             fill(tr("Ln {line}, Col {column}"), {{"line", std::to_string(status.line)},
                                                  {"column", std::to_string(status.column)}}));
    // Translators: three letters for overwriting and for inserting, as on the Insert key's lamp.
    set_text(mode_, status.overwrite ? tr("OVR") : tr("INS"));
    for (GtkWidget* panel : panels()) {
        gtk_widget_set_visible(panel, TRUE);
    }
}

void StatusBar::show_counts(const std::optional<TextCount>& document,
                            const std::optional<TextCount>& selection) {
    gtk_widget_set_visible(counts_, document ? TRUE : FALSE);
    if (!document) {
        return;
    }
    set_button_text(counts_, selection ? selected_words_text(selection->words, document->words)
                                       : words_text(document->words));
    set_text(counts_more_, selection ? counts_text(*selection) + "\n" + counts_text(*document)
                                     : counts_text(*document));
}

void StatusBar::show_no_document() {
    gtk_widget_set_visible(counts_, FALSE);
    for (GtkWidget* panel : panels()) {
        gtk_widget_set_visible(panel, FALSE);
    }
}

void StatusBar::show_message(const std::string& text, bool lasting) {
    const std::string message = short_words(text);
    if (message.empty()) {
        message_goes_.stop();
        bring_back();
        return;
    }
    if (lasting) {
        message_goes_.stop();
        if (lasting_shown_) { // it was read, and this one is news
            lasting_.clear();
        }
        if (std::find(lasting_.begin(), lasting_.end(), message) == lasting_.end()) {
            lasting_.push_back(message);
        }
        lasting_shown_ = false;
        show_lasting();
        return;
    }
    if (lasting_shown_) {
        lasting_.clear();
        lasting_shown_ = false;
    }
    set_text(message_, message);
    message_goes_.start(lasting_.empty() ? message_ms_ : over_lasting_ms_,
                        [this] { bring_back(); });
}

void StatusBar::show_lasting() {
    std::string all;
    for (const std::string& one : lasting_) {
        all += (all.empty() ? "" : " ") + one;
    }
    set_text(message_, all);
}

// Once: the next message ends them.
void StatusBar::bring_back() {
    show_lasting();
    lasting_shown_ = true;
}

void StatusBar::end_message(const std::string& text) {
    const auto one = std::find(lasting_.begin(), lasting_.end(), short_words(text));
    if (one == lasting_.end()) {
        return;
    }
    lasting_.erase(one);
    if (!message_goes_.pending()) { // no other message is over them
        show_lasting();
    }
}

std::array<GtkWidget*, 6> StatusBar::panels() const {
    return {language_, tab_width_, encoding_, line_ending_, position_, mode_};
}

} // namespace vermilion::ui
