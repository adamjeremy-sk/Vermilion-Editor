// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The buttons of one choice beside the rows of a diff pane.

#pragma once

#include <gtk/gtk.h>

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "ui/gtkx/object_ptr.h"
#include "ui/text_gutter.h"

namespace vermilion::ui {

// Draws a button with the symbolic icon `icon_name`, in the text's colour, at each of its rows, and
// nothing at the others.
class DiffChoiceColumn : public GutterColumn {
public:
    // `view` is borrowed and outlives this object.
    DiffChoiceColumn(GtkTextView* view, std::string icon_name)
        : view_(view), icon_name_(std::move(icon_name)) {}

    // Called with the row of a button that is clicked.
    void set_listener(std::function<void(std::size_t)> chosen) { chosen_ = std::move(chosen); }

    void set_shown(bool shown) { shown_ = shown; }
    bool shown() const { return shown_; }
    void set_wide(int pixels) { wide_ = pixels; }

    // The rows with a button, in order. `on` false draws them faint and takes no clicks.
    void set_rows(std::vector<std::size_t> rows, bool on);
    bool has(std::size_t row) const;
    bool on() const { return on_; }

    int width() const override { return shown_ ? wide_ : 0; }
    void draw(GtkSnapshot* snapshot, const GutterLine& line) override;
    bool takes_click(int line) const override { return on_ && has(static_cast<std::size_t>(line)); }
    void clicked(const GtkTextIter& line, int presses, GdkModifierType keys) override;

private:
    GtkIconPaintable* icon_of(int size);

    GtkTextView* view_;
    std::string icon_name_;
    gtkx::ObjectPtr<GtkIconPaintable> icon_; // looked up for icon_size_ at the first drawing
    int icon_size_ = 0;
    std::vector<std::size_t> rows_;
    bool shown_ = false;
    bool on_ = false;
    int wide_ = 0;
    std::function<void(std::size_t)> chosen_;
};

} // namespace vermilion::ui
