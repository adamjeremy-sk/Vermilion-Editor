// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Builds the list of tabs with their tick boxes and answers once.

#include "ui/tabs_question.h"

#include <algorithm>
#include <limits>
#include <memory>
#include <string>
#include <utility>

#include "core/search_messages.h"
#include "core/translate.h"
#include "gtkx/signal.h"
#include "ui/early_keys.h"

namespace vermilion::ui {

namespace {

constexpr int kMargin = 18;
constexpr int kSpacing = 12;
constexpr int kButtonSpacing = 6;
constexpr int kRowSpacing = 4;
constexpr int kColumnSpacing = 24;
constexpr int kMostNameChars = 60;
constexpr int kMostHeight = 360;

// Shared by the handlers of the window, and freed with them.
struct Question {
    struct Row {
        DocumentId id = 0;
        GtkWidget* check = nullptr; // borrowed
    };
    std::vector<Row> rows;
    std::function<void(const std::vector<DocumentId>&)> on_answer;
    GtkWindow* window = nullptr; // borrowed
    GtkWidget* go = nullptr;     // borrowed

    std::vector<DocumentId> ticked() const {
        std::vector<DocumentId> ids;
        for (const Row& row : rows) {
            if (gtk_check_button_get_active(GTK_CHECK_BUTTON(row.check)) != FALSE) {
                ids.push_back(row.id);
            }
        }
        return ids;
    }
};

void answer(Question& question, bool go) {
    if (!question.on_answer) {
        return;
    }
    const auto on_answer = std::exchange(question.on_answer, nullptr);
    const std::vector<DocumentId> ids = go ? question.ticked() : std::vector<DocumentId>{};
    gtk_window_destroy(question.window); // and `question` with it
    on_answer(ids);
}

GtkWidget* list_of(const std::shared_ptr<Question>& question,
                   const std::vector<ReplaceInTabs::Counted>& found) {
    GtkWidget* grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), kRowSpacing);
    gtk_grid_set_column_spacing(GTK_GRID(grid), kColumnSpacing);
    for (const ReplaceInTabs::Counted& one : found) {
        const auto same = std::count_if(found.begin(), found.end(), [&one](const auto& other) {
            return other.tab.name == one.tab.name;
        });
        const std::string& shown = same > 1 && !one.tab.path.empty() ? one.tab.path : one.tab.name;
        GtkWidget* name = gtk_label_new(shown.c_str());
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_width_chars( // what ellipsizes asks for no room by itself
            GTK_LABEL(name),
            static_cast<int>(std::min<glong>(g_utf8_strlen(shown.c_str(), -1), kMostNameChars)));
        gtk_label_set_max_width_chars(GTK_LABEL(name), kMostNameChars);
        gtk_label_set_xalign(GTK_LABEL(name), 0.0f);
        GtkWidget* check = gtk_check_button_new();
        gtk_check_button_set_child(GTK_CHECK_BUTTON(check), name);
        gtk_check_button_set_active(GTK_CHECK_BUTTON(check), TRUE);
        gtk_widget_set_hexpand(check, TRUE);
        if (!one.tab.path.empty()) {
            gtk_widget_set_tooltip_text(check, one.tab.path.c_str());
        }
        gtkx::connect<void(GtkCheckButton*)>(check, "toggled", [question](GtkCheckButton*) {
            gtk_widget_set_sensitive(question->go, question->ticked().empty() ? FALSE : TRUE);
        }).detach();
        constexpr std::uint64_t kMost = std::numeric_limits<int>::max();
        GtkWidget* count = gtk_label_new(
            match_count_message(0, static_cast<int>(std::min(one.matches, kMost))).c_str());
        gtk_label_set_xalign(GTK_LABEL(count), 1.0f);
        const int row = static_cast<int>(question->rows.size());
        gtk_grid_attach(GTK_GRID(grid), check, 0, row, 1, 1);
        gtk_grid_attach(GTK_GRID(grid), count, 1, row, 1, 1);
        question->rows.push_back({one.tab.id, check});
    }
    GtkWidget* scrolled = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scrolled), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scrolled), kMostHeight);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), grid);
    return scrolled;
}

GtkWidget* buttons_of(const std::shared_ptr<Question>& question) {
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, kButtonSpacing);
    gtk_widget_set_halign(box, GTK_ALIGN_END);
    question->go = gtk_button_new_with_mnemonic(tr("_Replace"));
    GtkWidget* cancel = gtk_button_new_with_mnemonic(tr("C_ancel"));
    gtk_box_append(GTK_BOX(box), question->go);
    gtk_box_append(GTK_BOX(box), cancel);
    // By a copy of its own: the answer frees the handler with what it holds.
    gtkx::connect<void(GtkButton*)>(question->go, "clicked", [question](GtkButton*) {
        const std::shared_ptr<Question> kept = question;
        answer(*kept, true);
    }).detach();
    gtkx::connect<void(GtkButton*)>(cancel, "clicked", [question](GtkButton*) {
        const std::shared_ptr<Question> kept = question;
        answer(*kept, false);
    }).detach();
    return box;
}

} // namespace

GtkWindow* ask_which_tabs(GtkWindow* parent, const std::vector<ReplaceInTabs::Counted>& found,
                          std::function<void(const std::vector<DocumentId>&)> on_answer) {
    auto question = std::make_shared<Question>();
    question->on_answer = std::move(on_answer);
    GtkWindow* window = GTK_WINDOW(gtk_window_new()); // GTK owns it
    question->window = window;
    gtk_window_set_title(window, tr("Replace in All Open Tabs"));
    gtk_window_set_transient_for(window, parent);
    gtk_window_set_modal(window, TRUE);
    gtk_window_set_destroy_with_parent(window, TRUE);
    gtk_window_set_resizable(window, FALSE);
    gtk_widget_add_css_class(GTK_WIDGET(window), "vm-main");
    gtk_widget_add_css_class(GTK_WIDGET(window), "vm-ask");
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, kSpacing);
    gtk_widget_set_margin_top(box, kMargin);
    gtk_widget_set_margin_bottom(box, kMargin);
    gtk_widget_set_margin_start(box, kMargin);
    gtk_widget_set_margin_end(box, kMargin);
    GtkWidget* message = gtk_label_new(tr("Replace all matches in these tabs?"));
    gtk_label_set_xalign(GTK_LABEL(message), 0.0f);
    gtk_widget_add_css_class(message, "vm-ask-message");
    gtk_box_append(GTK_BOX(box), message);
    gtk_box_append(GTK_BOX(box), list_of(question, found));
    gtk_box_append(GTK_BOX(box), buttons_of(question));
    gtk_window_set_child(window, box);
    gtk_window_set_default_widget(window, question->go);
    gtk_widget_grab_focus(question->go);

    gtkx::connect<gboolean(GtkWindow*)>(window, "close-request",
                                        [question](GtkWindow*) -> gboolean {
                                            const std::shared_ptr<Question> kept = question;
                                            answer(*kept, false);
                                            return TRUE;
                                        })
        .detach();
    GtkEventController* keys = gtk_event_controller_key_new(); // the window takes it over
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    gtkx::connect<gboolean(GtkEventControllerKey*, guint, guint, GdkModifierType)>(
        keys, "key-pressed",
        [question](GtkEventControllerKey*, guint key, guint, GdkModifierType) -> gboolean {
            if (key != GDK_KEY_Escape) {
                return FALSE;
            }
            const std::shared_ptr<Question> kept = question;
            answer(*kept, false);
            return TRUE;
        })
        .detach();
    gtk_widget_add_controller(GTK_WIDGET(window), keys);
    ignore_early_keys(window);
    gtk_window_present(window);
    return window;
}

} // namespace vermilion::ui
