// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Where the Replace window's Replace All works: the choice, and the work in all open tabs.

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/search_messages.h"
#include "core/search_options.h"
#include "core/search_replacement.h"
#include "core/translate.h"
#include "flow/glib_timer.h"
#include "ui/reader_name.h"
#include "ui/replace_window.h"
#include "ui/tabs_question.h"

namespace vermilion::ui {

void ReplaceWindow::on_scope_toggled() {
    if (syncing_) {
        return;
    }
    if (gtk_check_button_get_active(GTK_CHECK_BUTTON(selection_only_)) != FALSE) {
        if (!replace_.choose_scope(ReplaceScope::SelectionOnly)) {
            update_scope();
        }
    } else {
        const bool tabs = open_tabs_ != nullptr &&
                          gtk_check_button_get_active(GTK_CHECK_BUTTON(open_tabs_)) != FALSE;
        replace_.choose_scope(tabs ? ReplaceScope::OpenTabs : ReplaceScope::WholeDocument);
        update_scope(); // a document that is read-only may be in front of others
    }
}

void ReplaceWindow::cancel() {
    if (in_tabs_ && in_tabs_->active()) {
        in_tabs_->cancel();
    } else if (replace_.job_active()) {
        replace_.cancel_job();
    }
}

void ReplaceWindow::update_scope() {
    syncing_ = true;
    const bool at_work = running();
    const bool usable = !at_work && replace_.selection_available();
    gtk_widget_set_sensitive(selection_only_, usable ? TRUE : FALSE);
    const bool can_replace = !replace_.read_only();
    gtk_widget_set_sensitive(replace_button_, can_replace && !at_work ? TRUE : FALSE);
    const bool in_tabs = open_tabs_ != nullptr && replace_.scope() == ReplaceScope::OpenTabs;
    gtk_widget_set_sensitive(replace_all_button_, // Cancel while a job runs
                             can_replace || in_tabs || at_work ? TRUE : FALSE);
    if (in_tabs) {
        gtk_check_button_set_active(GTK_CHECK_BUTTON(open_tabs_), TRUE);
    } else if (replace_.scope() == ReplaceScope::SelectionOnly) {
        gtk_check_button_set_active(GTK_CHECK_BUTTON(selection_only_), TRUE);
    } else {
        gtk_check_button_set_active(GTK_CHECK_BUTTON(whole_document_), TRUE);
    }
    syncing_ = false;
}

void ReplaceWindow::build_tabs(GtkWidget* grid, int row) {
    open_tabs_ = check_box(tr("All open _tabs"));
    gtk_grid_attach(GTK_GRID(grid), open_tabs_, 0, row, 2, 1);
    gtk_check_button_set_group(GTK_CHECK_BUTTON(open_tabs_), GTK_CHECK_BUTTON(whole_document_));
    signals_.push_back(gtkx::connect<void(GtkCheckButton*)>(
        open_tabs_, "toggled", [this](GtkCheckButton*) { on_scope_toggled(); }));
    ReplaceInTabs::Host tabs;
    tabs.tabs = host_.open_tabs;
    tabs.lock = host_.lock_tab;
    tabs.unlock = host_.unlock_tab;
    tabs.choose = [this](const std::vector<ReplaceInTabs::Counted>& found) { ask_for_tabs(found); };
    tabs.progress = [this] {
        update_status();
        if (host_.message) {
            host_.message(in_tabs_->status());
        }
    };
    tabs.done = [this](const std::string& message) { on_tabs_done(message); };
    in_tabs_ = std::make_unique<ReplaceInTabs>(std::move(tabs), std::make_unique<GlibTimer>());
}

// The search in the active document rests meanwhile: each replacement would have it start again.
void ReplaceWindow::replace_in_tabs() {
    search_.apply();
    const SearchOptions options = search_.options();
    if (!search_enabled(options) || pattern_error(options).has_value() ||
        replacement_error(options, replace_.replacement()).has_value()) {
        update_status();
        return;
    }
    search_.set_status_frozen(true);
    search_.set_resting(true);
    in_tabs_->start(options, replace_.replacement());
    if (in_tabs_->active()) {
        show_job_running(true);
    }
    update_status();
}

void ReplaceWindow::ask_for_tabs(const std::vector<ReplaceInTabs::Counted>& found) {
    update_status();
    question_ = ask_which_tabs(window_, found, [this](const std::vector<DocumentId>& wanted) {
        question_ = nullptr;
        if (wanted.empty()) {
            in_tabs_->cancel();
        } else {
            in_tabs_->replace(wanted);
        }
        update_status();
    });
}

void ReplaceWindow::on_tabs_done(const std::string& message) {
    if (question_ != nullptr) { // the work was ended by something else
        gtk_window_destroy(std::exchange(question_, nullptr));
    }
    search_.set_resting(false);
    search_.show_message(message);
    search_.set_status_frozen(false);
    show_job_running(false);
    update_status();
    if (host_.message) {
        host_.message(message);
    }
    if (host_.job_ended) {
        host_.job_ended();
    }
}

} // namespace vermilion::ui
