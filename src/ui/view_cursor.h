// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The cursor of a view of our own text: whether it is seen, how it blinks and how it is painted.

#pragma once

#include <gtk/gtk.h>

#include <optional>

namespace vermilion::ui {

// It is seen while the view has the keyboard. It blinks as the desktop's settings say, and rests
// after a key or a move, and for good when nothing has happened for the time they give.
class ViewCursor {
public:
    // `view` is borrowed: this object goes with it.
    explicit ViewCursor(GtkWidget* view);
    ~ViewCursor() { drop(); }

    ViewCursor(const ViewCursor&) = delete;
    ViewCursor& operator=(const ViewCursor&) = delete;

    // Off at first: a view that is only read has none.
    void set_on(bool on);
    bool on() const { return on_; }
    // None: the text's colour.
    void set_colour(std::optional<GdkRGBA> colour);

    // For the tests: a display with several programs gives the keyboard to one of them.
    void show_without_keyboard() { anywhere_ = true; }

    // A key was pressed, or it stands elsewhere: it is wholly there, and begins anew.
    void rest();
    // When the view is disposed of.
    void drop();

    struct Place {
        double x = 0;
        double y = 0; // of the row's top
        double height = 1;
        double letter = 0; // the width of the letter that it covers; 0 for a line between two
    };
    void paint(GtkSnapshot* snapshot, const Place& place) const;
    // Another one that does not blink, whether this one is seen or not.
    void paint_still(GtkSnapshot* snapshot, const Place& place) const;

private:
    void paint_at(GtkSnapshot* snapshot, const Place& place, double strength) const;
    bool seen() const;
    void look(); // whether it has to blink now
    void stop();
    static gboolean tick(GtkWidget* view, GdkFrameClock* clock, gpointer cursor);

    GtkWidget* view_;
    bool on_ = false;
    bool anywhere_ = false;
    std::optional<GdkRGBA> colour_;
    guint tick_ = 0;
    gint64 since_ = 0; // when it began to blink, by the monotonic clock
    double strength_ = 1;
};

} // namespace vermilion::ui
