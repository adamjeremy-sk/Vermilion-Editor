// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Brings a place of a text into view for certain, also while GTK still measures the lines.

#pragma once

#include <gtk/gtk.h>

#include "flow/glib_timer.h"
#include "gtkx/object_ptr.h"
#include "gtkx/signal.h"

namespace vermilion::ui {

// GTK glides to a place in a fifth of a second, toward the height that it had at the beginning. On
// a long way it comes past lines that get their heights only then, which pushes the place further
// down, or ends the glide: the view stood thousands of lines away from the cursor. GTK also loses
// the place later, when it measures lines above it and the scroll bar does not yet reach as far
// down. So a long way is gone at once, and the place is held until the text keeps its height for a
// moment, or the person does something in the window. A short way is left to GTK. Main loop only.
class CursorArrival {
public:
    // `view` is borrowed and must outlive this object.
    explicit CursorArrival(GtkTextView* view) : view_(view) {}
    ~CursorArrival();

    CursorArrival(const CursorArrival&) = delete;
    CursorArrival& operator=(const CursorArrival&) = delete;

    // How the place is to stand in the view, as gtk_text_view_scroll_to_mark() takes it: at least
    // `margin` of the view's height from its edges, or with `align` at `yalign` of it.
    struct Standing {
        double margin = 0.0;
        bool align = false;
        double yalign = 0.0;
    };

    // GTK is sent to `place`, and the arrival seen to. In place of an earlier one.
    void go(const GtkTextIter& place, const Standing& standing);

    // The same for a way that GTK has just begun by itself.
    void see_to(const GtkTextIter& place, const Standing& standing);

    // Nothing is to arrive or held any more: another buffer, or another place to go to.
    void forget();

private:
    static gboolean on_check(gpointer data);
    void check_in(unsigned ms); // 0: once GTK has measured what it measures next
    void check();
    bool measured(const GtkTextIter& place) const;
    void watch();

    GtkTextView* view_;
    gtkx::ObjectPtr<GtkTextMark> mark_; // in the buffer while something is to arrive or held
    Standing standing_;
    bool first_ = false; // no check yet
    bool acted_ = false; // the person has done something
    int tries_ = 0;
    guint check_ = 0;
    GlibTimer quiet_; // runs while the place is held
    gtkx::SignalConnection measuring_;
    gtkx::SignalConnection acting_;
    GtkWidget* watched_ = nullptr;          // borrowed: the window, while watcher_ is on it
    GtkEventController* watcher_ = nullptr; // the window's
    gtkx::SignalConnection watched_gone_;
};

// Brings `place` of a code view (ui/code_view.h) into view with its arrival seen to; of any other
// view as GTK does it.
void bring_into_view(GtkTextView* view, const GtkTextIter& place,
                     const CursorArrival::Standing& standing);

} // namespace vermilion::ui
