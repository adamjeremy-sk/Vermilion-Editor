// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The diff pane: its view and buffers, the fill in slices on the main loop, and its look.

#include "ui/diff_pane.h"

#include <initializer_list>
#include <utility>

#include "ui/diff_colours.h"
#include "ui/editor_scheme.h"
#include "ui/font_css.h"

namespace vermilion::ui {

// The scrolled window is floating from gtk_scrolled_window_new() and adopt_floating sinks it
// into scrolled_; the view is floating from diff_text_view_new() too, and the scrolled window
// sinks it when it becomes its child.
DiffPane::DiffPane(PaneSide side)
    : side_(side),
      scrolled_(gtkx::ObjectPtr<GtkWidget>::adopt_floating(gtk_scrolled_window_new())) {
    view_ = diff_text_view_new();
    GtkTextView* text = GTK_TEXT_VIEW(view_);
    gtk_text_view_set_editable(text, FALSE);
    gtk_text_view_set_cursor_visible(text, FALSE);
    gtk_text_view_set_monospace(text, TRUE);
    gtk_text_view_set_wrap_mode(text, GTK_WRAP_NONE);
    gtk_source_view_set_show_line_numbers(GTK_SOURCE_VIEW(view_), FALSE);
    gtk_source_view_set_highlight_current_line(GTK_SOURCE_VIEW(view_), FALSE);
    gtk_widget_add_css_class(view_, kEditorFontClass);
    empty_ = make_buffer();
    gtk_text_view_set_buffer(text, GTK_TEXT_BUFFER(empty_.get()));
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled_.get()), GTK_POLICY_AUTOMATIC,
                                   GTK_POLICY_AUTOMATIC);
    gtk_widget_set_hexpand(scrolled_.get(), TRUE);
    gtk_widget_set_vexpand(scrolled_.get(), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled_.get()), view_);
    paint_.colours = diff_shade_colours(nullptr, false);
    paint_.band = diff_band_colours(nullptr, false);
    diff_text_view_set_paint(view_, &paint_);
}

DiffPane::~DiffPane() {
    stop_fill();
    diff_text_view_set_paint(view_, nullptr); // the view may live on in a parent
}

void DiffPane::apply_look(const EditorLook& look) {
    scheme_ = gtkx::ObjectPtr<GtkSourceStyleScheme>::ref(editor_scheme(look.dark));
    if (scheme_) {
        for (GtkSourceBuffer* buffer : {empty_.get(), shown_.get(), next_.get()}) {
            if (buffer != nullptr) {
                gtk_source_buffer_set_style_scheme(buffer, scheme_.get());
            }
        }
    }
    paint_.colours = diff_shade_colours(scheme_.get(), look.dark);
    paint_.band = diff_band_colours(scheme_.get(), look.dark);
    gtk_source_view_set_tab_width(GTK_SOURCE_VIEW(view_), static_cast<guint>(look.tab_width));
    diff_text_view_set_paint(view_, &paint_);
}

void DiffPane::show(std::string text, const DiffLayout& layout, std::function<void()> done) {
    stop_fill();
    show_empty();
    next_ = make_buffer();
    text_ = std::move(text);
    offset_ = 0;
    runs_ = shade_runs(layout, side_);
    done_ = std::move(done);
    // this is safe: the pane removes the source before it dies; the priority is below GTK's
    // redraw, so frames are painted between slices.
    fill_source_ = g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, &DiffPane::on_fill, this, nullptr);
}

void DiffPane::clear() {
    stop_fill();
    show_empty();
}

void DiffPane::set_band(std::size_t begin, std::size_t end) {
    paint_.band_begin = begin;
    paint_.band_end = end;
    diff_text_view_set_paint(view_, &paint_);
}

gboolean DiffPane::on_fill(gpointer data) {
    return static_cast<DiffPane*>(data)->fill_slice() ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

bool DiffPane::fill_slice() {
    const std::size_t end = next_slice_end(text_, offset_, kDiffFillSlice);
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(next_.get());
    GtkTextIter at;
    gtk_text_buffer_get_end_iter(buffer, &at);
    gtk_text_buffer_insert(buffer, &at, text_.data() + offset_, static_cast<int>(end - offset_));
    offset_ = end;
    if (offset_ < text_.size()) {
        return true;
    }
    finish_fill();
    return false;
}

void DiffPane::finish_fill() {
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(next_.get());
    GtkTextIter at;
    gtk_text_buffer_get_start_iter(buffer, &at);
    gtk_text_buffer_place_cursor(buffer, &at); // the insert mark has right gravity
    gtk_text_view_set_buffer(GTK_TEXT_VIEW(view_), buffer);
    shown_ = std::move(next_);
    paint_.runs = std::move(runs_);
    runs_.clear();
    diff_text_view_set_paint(view_, &paint_);
    std::string().swap(text_);
    offset_ = 0;
    fill_source_ = 0; // the source ends because on_fill returns false; a done that calls show()
                      // sets a new source, so this comes before done
    std::function<void()> done = std::move(done_);
    done_ = nullptr;
    if (done) {
        done();
    }
}

void DiffPane::stop_fill() {
    if (fill_source_ != 0) {
        g_source_remove(fill_source_);
        fill_source_ = 0;
    }
    next_.reset();
    std::string().swap(text_);
    offset_ = 0;
    runs_.clear();
    done_ = nullptr; // a stopped fill's done is never called
}

void DiffPane::show_empty() {
    gtk_text_view_set_buffer(GTK_TEXT_VIEW(view_), GTK_TEXT_BUFFER(empty_.get()));
    shown_.reset();
    paint_.runs.clear();
    paint_.band_begin = 0;
    paint_.band_end = 0;
    diff_text_view_set_paint(view_, &paint_);
}

gtkx::ObjectPtr<GtkSourceBuffer> DiffPane::make_buffer() const {
    auto buffer = gtkx::ObjectPtr<GtkSourceBuffer>::adopt(gtk_source_buffer_new(nullptr));
    gtk_text_buffer_set_enable_undo(GTK_TEXT_BUFFER(buffer.get()), FALSE);
    gtk_source_buffer_set_highlight_matching_brackets(buffer.get(), FALSE);
    if (scheme_) {
        gtk_source_buffer_set_style_scheme(buffer.get(), scheme_.get());
    }
    return buffer;
}

} // namespace vermilion::ui
