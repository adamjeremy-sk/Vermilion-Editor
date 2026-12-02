// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The diff pane: its view and buffers, the fill in slices on the main loop, and its look.

#include "ui/diff_pane.h"

#include <algorithm>
#include <initializer_list>
#include <utility>

#include "ui/diff_colours.h"
#include "ui/editor_scheme.h"
#include "ui/font_css.h"
#include "ui/source_language.h"

namespace vermilion::ui {

namespace {
// The pane's own mark in a buffer and how far down the pane a row goes.
constexpr char kRowMark[] = "vermilion-diff-row";
constexpr double kRowAlign = 0.25;
} // namespace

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
    marker_text_ = diff_marker_text_fallback(false);
    diff_text_view_set_paint(view_, &paint_);
    // The controllers belong to the view; the pane disconnects from them before it goes.
    GtkGesture* click = gtk_gesture_click_new(); // floating; the view owns it from the add
    gtk_event_controller_set_name(GTK_EVENT_CONTROLLER(click), kDiffPaneClickController);
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
    gtk_widget_add_controller(view_, GTK_EVENT_CONTROLLER(click));
    click_signal_ = gtkx::connect<void(GtkGestureClick*, int, double, double)>(
        click, "released", [this](GtkGestureClick*, int, double x, double y) { click_at(x, y); });
    GtkEventController* motion = gtk_event_controller_motion_new(); // floating; the view owns it
    gtk_event_controller_set_name(motion, kDiffPaneMotionController);
    gtk_widget_add_controller(view_, motion);
    motion_signal_ = gtkx::connect<void(GtkEventControllerMotion*, double, double)>(
        motion, "motion",
        [this](GtkEventControllerMotion*, double x, double y) { hover_at(x, y); });
    leave_signal_ = gtkx::connect<void(GtkEventControllerMotion*)>(
        motion, "leave", [this](GtkEventControllerMotion*) { set_pointer(false); });
}

DiffPane::~DiffPane() {
    stop_fill();
    stop_scroll();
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
    marker_text_ = diff_marker_text_colour(scheme_.get(), look.dark);
    const GdkRGBA& row = paint_.colours[static_cast<std::size_t>(RowShade::Marker)];
    for (FoldTags* tags : {&shown_tags_, &next_tags_}) {
        if (tags->marker != nullptr) {
            set_marker_colours(*tags, marker_text_, row);
        }
    }
    gtk_source_view_set_tab_width(GTK_SOURCE_VIEW(view_), static_cast<guint>(look.tab_width));
    diff_text_view_set_paint(view_, &paint_);
}

void DiffPane::set_syntax_file(const std::string& file) {
    language_ = gtkx::ObjectPtr<GtkSourceLanguage>::ref(guess_source_language(file));
}

void DiffPane::show(std::string text, const DiffLayout& layout, std::function<void()> done) {
    stop_fill();
    show_empty();
    next_ = make_buffer();
    next_tags_ = add_fold_tags(GTK_TEXT_BUFFER(next_.get()), marker_text_,
                               paint_.colours[static_cast<std::size_t>(RowShade::Marker)]);
    folds_ = layout.folds;
    folds_tagged_ = 0;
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

void DiffPane::scroll_to_row(std::size_t row) {
    scroll_row_ = row;
    if (scroll_source_ == 0) {
        // this is safe: the pane removes the source before it dies.
        scroll_source_ = g_idle_add_full(G_PRIORITY_LOW, &DiffPane::on_scroll, this, nullptr);
    }
}

gboolean DiffPane::on_scroll(gpointer data) {
    DiffPane* pane = static_cast<DiffPane*>(data);
    pane->scroll_source_ = 0;
    pane->scroll_now();
    return G_SOURCE_REMOVE;
}

void DiffPane::scroll_now() {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(view_));
    const int lines = gtk_text_buffer_get_line_count(buffer);
    const int row =
        static_cast<int>(scroll_row_ < static_cast<std::size_t>(lines) ? scroll_row_ : lines - 1);
    GtkTextIter at;
    gtk_text_buffer_get_iter_at_line(buffer, &at, row);
    GtkTextMark* mark = gtk_text_buffer_get_mark(buffer, kRowMark);
    if (mark == nullptr) {
        mark = gtk_text_buffer_create_mark(buffer, kRowMark, &at, TRUE);
    } else {
        gtk_text_buffer_move_mark(buffer, mark, &at);
    }
    gtk_text_view_scroll_to_mark(GTK_TEXT_VIEW(view_), mark, 0.0, TRUE, 0.0, kRowAlign);
}

void DiffPane::stop_scroll() {
    if (scroll_source_ != 0) {
        g_source_remove(scroll_source_);
        scroll_source_ = 0;
    }
}

gboolean DiffPane::on_fill(gpointer data) {
    return static_cast<DiffPane*>(data)->fill_slice() ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}

bool DiffPane::fill_slice() {
    GtkTextBuffer* buffer = GTK_TEXT_BUFFER(next_.get());
    if (offset_ < text_.size()) {
        const std::size_t end = next_slice_end(text_, offset_, kDiffFillSlice);
        GtkTextIter at;
        gtk_text_buffer_get_end_iter(buffer, &at);
        gtk_text_buffer_insert(buffer, &at, text_.data() + offset_,
                               static_cast<int>(end - offset_));
        offset_ = end;
        if (offset_ < text_.size() || folds_tagged_ < folds_.size()) {
            return true;
        }
    } else {
        const std::size_t end = std::min(folds_tagged_ + kDiffFoldBatch, folds_.size());
        tag_folds(buffer, next_tags_, folds_, folds_tagged_, end);
        folds_tagged_ = end;
        if (folds_tagged_ < folds_.size()) {
            return true;
        }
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
    // The language only now: the text and its folds went in without it (design item 17).
    gtk_source_buffer_set_language(next_.get(), language_.get());
    shown_ = std::move(next_);
    shown_tags_ = next_tags_;
    next_tags_ = FoldTags{};
    shown_folds_ = std::move(folds_);
    folds_.clear();
    folds_tagged_ = 0;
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
    next_tags_ = FoldTags{};
    std::string().swap(text_);
    offset_ = 0;
    runs_.clear();
    folds_.clear();
    folds_tagged_ = 0;
    done_ = nullptr; // a stopped fill's done is never called
}

void DiffPane::show_empty() {
    stop_scroll();
    gtk_text_view_set_buffer(GTK_TEXT_VIEW(view_), GTK_TEXT_BUFFER(empty_.get()));
    shown_.reset();
    shown_tags_ = FoldTags{};
    shown_folds_.clear();
    opened_.clear();
    all_shown_ = false;
    set_pointer(false);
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
