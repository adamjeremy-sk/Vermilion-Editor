// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The change banner: a label and three buttons in a box (the third only with a label), shown above
// a document's text.

#include "ui/change_banner.h"

#include <utility>

namespace vermilion::ui {

ChangeBanner::ChangeBanner(Callbacks callbacks) : callbacks_(std::move(callbacks)) {
    box_ = gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6));
    gtk_widget_add_css_class(box_.get(), "vm-change-banner");
    label_ = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(label_), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(label_), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(label_), PANGO_WRAP_WORD_CHAR); // a long file name too
    gtk_widget_set_hexpand(label_, TRUE);
    merge_ = gtk_button_new_with_label("");
    primary_ = gtk_button_new_with_label("");
    secondary_ = gtk_button_new_with_label("");
    third_ = gtk_button_new_with_label("");
    gtk_widget_set_valign(merge_, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(primary_, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(secondary_, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(third_, GTK_ALIGN_CENTER);
    gtk_widget_set_visible(third_, FALSE);
    gtk_widget_set_visible(merge_, FALSE);
    gtk_box_append(GTK_BOX(box_.get()), label_);
    gtk_box_append(GTK_BOX(box_.get()), merge_);
    gtk_box_append(GTK_BOX(box_.get()), primary_);
    gtk_box_append(GTK_BOX(box_.get()), secondary_);
    gtk_box_append(GTK_BOX(box_.get()), third_);
    gtk_widget_set_visible(box_.get(), FALSE);
    merge_clicked_ = gtkx::connect<void(GtkButton*)>(merge_, "clicked", [this](GtkButton*) {
        std::function<void()> run = callbacks_.merge;
        if (run) {
            run();
        }
    });
    primary_clicked_ = gtkx::connect<void(GtkButton*)>(primary_, "clicked", [this](GtkButton*) {
        std::function<void()> run = callbacks_.primary;
        if (run) {
            run();
        }
    });
    secondary_clicked_ = gtkx::connect<void(GtkButton*)>(secondary_, "clicked", [this](GtkButton*) {
        std::function<void()> run = callbacks_.secondary;
        if (run) {
            run();
        }
    });
    third_clicked_ = gtkx::connect<void(GtkButton*)>(third_, "clicked", [this](GtkButton*) {
        std::function<void()> run = callbacks_.third;
        if (run) {
            run();
        }
    });
}

void ChangeBanner::show(const std::string& text, const std::string& primary_label,
                        const std::string& secondary_label, const std::string& third_label,
                        const std::string& merge_label) {
    stay();
    text_ = text;
    gtk_label_set_text(GTK_LABEL(label_), text.c_str());
    gtk_button_set_label(GTK_BUTTON(primary_), primary_label.c_str());
    gtk_button_set_label(GTK_BUTTON(secondary_), secondary_label.c_str());
    gtk_button_set_label(GTK_BUTTON(third_), third_label.c_str());
    gtk_widget_set_visible(third_, third_label.empty() ? FALSE : TRUE);
    gtk_button_set_label(GTK_BUTTON(merge_), merge_label.c_str());
    gtk_widget_set_visible(merge_, merge_label.empty() ? FALSE : TRUE);
    gtk_widget_set_visible(box_.get(), TRUE);
}

ChangeBanner::~ChangeBanner() {
    stay();
}

void ChangeBanner::hide() {
    stay();
    gtk_widget_set_visible(box_.get(), FALSE);
    text_.clear();
    gtk_label_set_text(GTK_LABEL(label_), "");
}

void ChangeBanner::hide_after_drawing() {
    if (gtk_widget_get_mapped(box_.get()) == FALSE) {
        hide(); // nothing is drawn, and nothing is laid out
        return;
    }
    stay();
    text_.clear();
    frames_left_ = 3;
    leaving_ = gtk_widget_add_tick_callback(
        box_.get(),
        [](GtkWidget*, GdkFrameClock*, gpointer data) -> gboolean {
            auto* self = static_cast<ChangeBanner*>(data);
            if (--self->frames_left_ > 0) {
                return G_SOURCE_CONTINUE;
            }
            self->leaving_ = 0; // it ends by what this returns
            self->hide();
            return G_SOURCE_REMOVE;
        },
        this, nullptr);
}

// Drops a hide_after_drawing() that is on its way.
void ChangeBanner::stay() {
    if (leaving_ != 0) {
        gtk_widget_remove_tick_callback(box_.get(), leaving_);
        leaving_ = 0;
    }
}

bool ChangeBanner::visible() const {
    return leaving_ == 0 && gtk_widget_get_visible(box_.get()) != FALSE;
}

} // namespace vermilion::ui
