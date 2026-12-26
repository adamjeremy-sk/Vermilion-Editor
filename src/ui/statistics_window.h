// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Tools > Statistics: the words, characters and lines of the document and of the selection.

#pragma once

#include <gtk/gtk.h>

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/text_words.h"
#include "ui/gtkx/signal.h"

namespace vermilion::ui {

// A small window that stays open beside the text and is given every new count. GTK owns the window;
// this object must be destroyed when the window emits "destroy". Main loop only.
class StatisticsWindow {
public:
    // Built hidden, as a transient child of `parent` (borrowed; the window is destroyed with it).
    // `closed` is called once the window is hidden again (Escape, Close, the title bar).
    StatisticsWindow(GtkWindow* parent, std::function<void()> closed);

    StatisticsWindow(const StatisticsWindow&) = delete;
    StatisticsWindow& operator=(const StatisticsWindow&) = delete;

    GtkWindow* window() const { return window_; }
    bool is_open() const;
    void open();
    void close();

    // `name` is the document's; empty without one. A count that is not there yet shows as "…",
    // and without a selection its column is empty.
    void show(const std::string& name, const std::optional<TextCount>& document,
              const std::optional<TextCount>& selection);

private:
    void build(GtkWindow* parent);

    std::function<void()> closed_;
    GtkWindow* window_ = nullptr; // borrowed; GTK owns it, and it the widgets below
    GtkWidget* name_ = nullptr;
    std::array<GtkWidget*, 3> document_{}; // words, characters, lines
    std::array<GtkWidget*, 3> selection_{};
    std::vector<gtkx::SignalConnection> signals_;
};

} // namespace vermilion::ui
