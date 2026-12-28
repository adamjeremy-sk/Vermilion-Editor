// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Find in the diff window: which pane it searches, the folds shown for it, and its Find window.

#include "ui/diff_find.h"

#include <utility>

#include "ui/own_view.h"

namespace vermilion::ui {

DiffFind::DiffFind(GtkWindow* window, DiffView& view, std::unique_ptr<DebounceTimer> timer)
    : window_(window), view_(view), controller_(std::move(timer)) {
    focus_signal_ = gtkx::connect<void(GObject*, GParamSpec*)>(
        window_, "notify::focus-widget", [this](GObject*, GParamSpec*) { focus_moved(); });
    controller_.set_on_found_later([this](const FindResult& result) {
        if (result.found) {
            own_view_show_cursor(searched_view());
        }
    });
    focus_moved();
}

DiffFind::~DiffFind() {
    if (find_ != nullptr) {
        GtkWindow* window = find_->window();
        find_destroy_.disconnect();
        find_.reset();
        gtk_window_destroy(window);
    }
}

void DiffFind::open() {
    show_all();
    restart();
    if (find_ == nullptr) {
        FindWindow::Host host;
        host.active_view = [this] { return searched_view(); };
        host.closed = [this] { closed(); };
        find_ = std::make_unique<FindWindow>(window_, controller_, std::move(host));
        find_destroy_ = gtkx::connect<void(GtkWidget*)>(GTK_WIDGET(find_->window()), "destroy",
                                                        [this](GtkWidget*) { find_.reset(); });
    }
    find_->open(selected_find_text(searched().text()));
}

bool DiffFind::is_open() const {
    return find_ != nullptr && find_->is_open();
}

void DiffFind::folds_changed() {
    if (showing_) {
        return;
    }
    const std::size_t count = view_.fold_count();
    const bool arrived = folds_ == 0 && count != 0;
    folds_ = count;
    if (!is_open()) {
        return;
    }
    if (arrived) {
        show_all();
    }
    restart();
}

void DiffFind::focus_moved() {
    GtkWidget* focus = gtk_window_get_focus(window_);
    if (focus != view_.left().view() && focus != view_.right().view()) {
        return;
    }
    left_searched_ = focus == view_.left().view();
    if (is_open()) {
        follow();
    }
}

void DiffFind::follow() {
    controller_.search_in(searched().searched());
}

void DiffFind::restart() {
    // A search does not notice text being hidden or shown, and a new session counts the text in
    // view (amendment A8).
    controller_.search_in({});
    follow();
}

void DiffFind::show_all() {
    if (view_.fold_count() == 0 || view_.folds_shown()) {
        return;
    }
    showing_ = true;
    view_.show_all_folds(true);
    showing_ = false;
}

void DiffFind::closed() {
    controller_.search_in({});
    gtk_window_present(window_);
    gtk_widget_grab_focus(searched_view());
}

} // namespace vermilion::ui
