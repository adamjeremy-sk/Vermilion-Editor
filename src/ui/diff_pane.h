// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// One pane of the diff window: a scrolled diff text view whose text is filled in slices.

#pragma once

#include <gtk/gtk.h>
#include <gtksourceview/gtksource.h>

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "core/diff_fill.h"
#include "core/diff_rows.h"
#include "core/editor_look.h"
#include "ui/diff_text_view.h"
#include "ui/gtkx/object_ptr.h"

namespace vermilion::ui {

// One side of the diff window (amendment A11): a scrolled window holding a diff text view that
// shows one pane text of a DiffReport (core/diff_job.h) with the colours of its rows. The view is
// read-only with no visible cursor, never wraps, has no line numbers and no current-line band,
// and carries the class kEditorFontClass (ui/font_css.h), so it has the editor's font. Every
// buffer of the pane is a GtkSourceBuffer without bracket matching and without undo. The text is
// filled on the main loop in slices (next_slice_end() of kDiffFillSlice bytes, one slice per idle
// call, below GTK's redraw priority) into a buffer that no view holds, while the view shows an
// empty buffer; the filled buffer is then attached, so the fill costs no layout. Main loop only.
class DiffPane {
public:
    // An empty pane for `side`. Its paint, set on the view for the pane's whole life, has no runs,
    // no band, and the colours diff_shade_colours(nullptr, false) and diff_band_colours(nullptr,
    // false) (the light ones) until apply_look().
    explicit DiffPane(PaneSide side);
    // Stops a fill (its `done` is never called) and takes the paint off the view, which may live
    // on in a parent after the pane is gone.
    ~DiffPane();

    DiffPane(const DiffPane&) = delete;
    DiffPane& operator=(const DiffPane&) = delete;

    // The scrolled window (the pane holds a reference; a parent takes its own).
    GtkWidget* widget() const { return scrolled_.get(); }
    // The diff text view inside it (borrowed: the scrolled window owns it).
    GtkWidget* view() const { return view_; }

    // Sets the scheme editor_scheme(look.dark) on every buffer of the pane (the empty one, the one
    // shown and the one being filled) and on every buffer it makes later, the paint's colours to
    // diff_shade_colours() and its band colours to diff_band_colours() of that scheme, and the
    // view's tab width; then redraws. The current-line band of the look is not used (the panes
    // never show it), nor its font (the class gives it).
    void apply_look(const EditorLook& look);

    // Shows `text` (UTF-8: the rows joined by LF, as DiffReport gives a pane text, so row r is
    // line r) with the colours of the rows of `layout` on this pane's side. First stops a fill in
    // progress (its `done` is never called). The view at once shows the empty buffer, no colours
    // and no band; `text` goes into a new buffer, one slice per idle call. When all of it is in,
    // the cursor is put at the start, the buffer is attached to the view, the paint gets the runs
    // shade_runs(layout, side), and then `done` (may be empty) is called, last: it may call show()
    // or clear() again, but must not destroy the pane. `done` is never called from inside show(),
    // not even for an empty text.
    void show(std::string text, const DiffLayout& layout, std::function<void()> done);

    // Stops a fill in progress (its `done` is never called), then shows the empty buffer, no
    // colours and no band.
    void clear();

    // The band of the current change: the rows `begin` to `end` (not included) are painted in the
    // band colours of their shades; begin == end takes the band away. Redraws. The band stays
    // until the next set_band(), show() or clear().
    void set_band(std::size_t begin, std::size_t end);

    // Scrolls the view so that the top of `row` (line `row` of the text shown when the scroll
    // runs; a row past the last is the last row) is a quarter of the way down the pane and the
    // start of its line is at the left edge, as GTK scrolls to a line start (to the left margin).
    // The scroll runs from an idle callback of G_PRIORITY_LOW, so after GTK has laid out the whole
    // text: earlier, GTK places a far row by the heights of lines it has not laid out yet and
    // misses it. A call while a scroll waits replaces its row; show(), clear() and the pane's
    // destruction cancel it.
    void scroll_to_row(std::size_t row);

    // True while a scroll of scroll_to_row() waits to run.
    bool scrolling() const { return scroll_source_ != 0; }

    // True from show() until its fill ends (just before its `done`) or is stopped.
    bool filling() const { return fill_source_ != 0; }

private:
    // The idle callback of the fill; `data` is the pane.
    static gboolean on_fill(gpointer data);
    // Inserts the next slice; true while more remain, false once finish_fill() has run.
    bool fill_slice();
    // Attaches the filled buffer, paints its runs and calls `done` last.
    void finish_fill();
    // Removes the idle source and drops what the fill held (buffer, text, runs, done).
    void stop_fill();
    // The idle callback of scroll_to_row(); `data` is the pane.
    static gboolean on_scroll(gpointer data);
    // Scrolls to scroll_row_ in the text shown now.
    void scroll_now();
    // Removes the idle source of a scroll that waits.
    void stop_scroll();
    // Cancels a scroll that waits; the view shows the empty buffer, and the paint has no runs and
    // no band.
    void show_empty();
    // A new buffer: no bracket matching, no undo, the scheme of apply_look() when there is one.
    gtkx::ObjectPtr<GtkSourceBuffer> make_buffer() const;

    PaneSide side_;
    gtkx::ObjectPtr<GtkWidget> scrolled_;
    GtkWidget* view_ = nullptr;                    // owned by scrolled_
    gtkx::ObjectPtr<GtkSourceStyleScheme> scheme_; // the look's; null before apply_look()
    gtkx::ObjectPtr<GtkSourceBuffer> empty_;       // empty: shown during a fill and after clear()
    gtkx::ObjectPtr<GtkSourceBuffer> shown_;       // the filled buffer the view shows, or null
    gtkx::ObjectPtr<GtkSourceBuffer> next_;        // the buffer being filled, or null
    std::string text_;                             // the text being filled
    std::size_t offset_ = 0;                       // the bytes of text_ already in next_
    std::vector<ShadeRun> runs_;                   // the runs of the text being filled
    std::function<void()> done_;                   // the fill's done
    guint fill_source_ = 0;                        // the fill's idle source, or 0
    std::size_t scroll_row_ = 0;                   // the row of the scroll that waits
    guint scroll_source_ = 0;                      // its idle source, or 0
    DiffPaint paint_;                              // borrowed by the view
};

} // namespace vermilion::ui
