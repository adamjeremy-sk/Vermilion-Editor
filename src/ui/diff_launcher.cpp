// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Runs the diff window's comparisons: the window, the worker and Refresh.

#include "ui/diff_launcher.h"

#include <glib.h>
#include <utility>

namespace vermilion::ui {

std::string time_of_day(GDateTime* time) {
    if (time == nullptr) {
        return std::string();
    }
    g_autofree char* text = g_date_time_format(time, "%H:%M:%S");
    return text == nullptr ? std::string() : std::string(text);
}

std::string local_time_text() {
    g_autoptr(GDateTime) now = g_date_time_new_now_local();
    return time_of_day(now);
}

std::string diff_title(std::string_view label, std::string_view time) {
    std::string result(label);
    result += " (";
    result += time;
    result += ")";
    return result;
}

DiffLauncher::DiffLauncher(GtkApplication* app, DiffClock clock)
    : app_(app), clock_(clock ? std::move(clock) : DiffClock(local_time_text)) {}

DiffLauncher::~DiffLauncher() {
    scope_.reset();
    if (window_ != nullptr) {
        GtkWindow* window = window_->window();
        window_destroy_.disconnect();
        window_.reset();
        gtk_window_destroy(window);
    }
}

void DiffLauncher::compare(Request request) {
    if (window_ == nullptr) {
        open_window(request.parent);
    }
    current_ = std::move(request);
    window_->present();
    start();
}

void DiffLauncher::open_window(GtkWindow* parent) {
    DiffWindow::Host host;
    host.refresh = [this] { start(); };
    window_ = std::make_unique<DiffWindow>(app_, parent, std::move(host));
    window_destroy_ = gtkx::connect<void(GtkWidget*)>(GTK_WIDGET(window_->window()), "destroy",
                                                      [this](GtkWidget*) { on_destroyed(); });
}

void DiffLauncher::start() {
    // The old scope goes, so the comparison in progress never delivers.
    scope_ = std::make_unique<BackgroundScope>();
    std::optional<DiffRequest> sides;
    if (current_.take) {
        sides = current_.take();
    }
    DiffView& view = window_->view();
    if (!sides) {
        busy_ = false;
        view.show_message(std::string(kDiffGoneMessage));
        return;
    }
    const std::string time = clock_();
    view.set_titles(diff_title(current_.left_label, time), diff_title(current_.right_label, time));
    view.show_message(std::string(kDiffComparingMessage));
    busy_ = true;
    auto request = std::make_shared<DiffRequest>(std::move(*sides));
    scope_->run<DiffSnapshot>(
        [request](const CancelCheck& cancelled) { return read_sides(*request, cancelled); },
        [this](DiffSnapshot snapshot) { on_read(std::move(snapshot)); },
        BackgroundPriority::Normal);
}

void DiffLauncher::on_read(DiffSnapshot snapshot) {
    auto shared = std::make_shared<DiffSnapshot>(std::move(snapshot));
    scope_->run<DiffReport>(
        [shared](const CancelCheck& cancelled) { return compare_sides(*shared, cancelled); },
        [this](DiffReport report) { on_report(std::move(report)); }, BackgroundPriority::Normal);
}

void DiffLauncher::on_report(DiffReport report) {
    window_->view().show(report, [this] { busy_ = false; });
}

void DiffLauncher::on_destroyed() {
    current_ = Request{};
    scope_.reset();
    window_.reset();
    busy_ = false;
}

} // namespace vermilion::ui
