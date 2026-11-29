// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The body of the diff window: the two panes side by side under their titles, and a status line.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <string>

#include "core/diff_job.h"
#include "core/editor_look.h"
#include "ui/diff_pane.h"
#include "ui/gtkx/object_ptr.h"

namespace vermilion::ui {

// The body of the diff window (M2.6): a vertical box that holds a row of two columns of the same
// width, then the status line. The left column holds the left title, then the pane of
// PaneSide::Left; the right column the right title, then the pane of PaneSide::Right. A title is
// a label that cuts a long text in the middle. Each pane's scrolled window has the class
// "vm-editor-well", so it is drawn sunken like the editor. The status line is a box of the class
// "vm-statusbar" holding the message (class "vm-status-message", cut at the end) and, at its
// right, the formats of the two sides in a panel of the class "vm-status-panel", which is hidden
// while it has no text. Read-only: nothing in it changes a text or a file. Main loop only.
class DiffView {
public:
    // Empty panes, empty titles, an empty message, the formats panel hidden.
    DiffView();

    DiffView(const DiffView&) = delete;
    DiffView& operator=(const DiffView&) = delete;

    // The vertical box (the view holds a reference; a parent takes its own).
    GtkWidget* widget() const { return root_.get(); }
    DiffPane& left() { return left_; }
    DiffPane& right() { return right_; }

    // Both panes take `look` (DiffPane::apply_look).
    void apply_look(const EditorLook& look);

    // The titles above the left and the right pane ("On disk: main.cpp (12:04:31)").
    void set_titles(const std::string& left, const std::string& right);
    std::string left_title() const;
    std::string right_title() const;

    // Shows `report`. A Cancelled report changes nothing, and its `done` is never called.
    // Otherwise the fills in progress are stopped first (their `done` is never called), and the
    // message and the formats panel change at once: for a Problem the message is report.message
    // and the formats panel is hidden, and both panes show an empty text with an empty layout;
    // for Identical and Different the message is report.message, the formats panel shows
    // report.formats, the left pane shows report.left_text and the right pane report.right_text,
    // both with report.layout. The panes fill in slices (DiffPane::show). `done` (may be empty)
    // is called once, when both panes have their text, never from inside show(); it may call
    // show() or show_message() again, but must not destroy the view.
    void show(const DiffReport& report, std::function<void()> done);

    // Stops the fills in progress (their `done` is never called), empties both panes (no text, no
    // colours), shows `text` as the message and hides the formats panel. The titles stay.
    void show_message(const std::string& text);

    // The text of the message of the status line.
    std::string message() const;
    // The text of the formats panel, and whether the panel is shown.
    std::string formats() const;
    bool formats_shown() const;
    // True while either pane is filling.
    bool filling() const;

    // The width in pixels of the text area of a pane that shows `columns` columns of its font with
    // room for one more (the cursor), its left and right margins included.
    int text_width(int columns) const;
    // The height in pixels of the text area of a pane that shows `lines` lines of its font, its
    // top and bottom margins included.
    int text_height(int lines) const;

private:
    // Called by each pane's `done`; calls the view's `done` when it is the second.
    void pane_done();

    gtkx::ObjectPtr<GtkWidget> root_;
    DiffPane left_{PaneSide::Left};
    DiffPane right_{PaneSide::Right};
    GtkWidget* left_title_ = nullptr; // the labels are borrowed; root_ owns them
    GtkWidget* right_title_ = nullptr;
    GtkWidget* message_ = nullptr;
    GtkWidget* formats_ = nullptr;
    int waiting_ = 0;            // the panes still filling for the report of done_
    std::function<void()> done_; // the done of the report being shown
};

} // namespace vermilion::ui
