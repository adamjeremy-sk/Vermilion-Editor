// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Text that is dragged out of a view of our own text, and into it.

#pragma once

#include <gtk/gtk.h>

#include <memory>
#include <optional>
#include <string>

#include "text/followed_range.h"
#include "text/own_text.h"

namespace vermilion::ui {

// What is selected is moved, or with Ctrl copied, within the text in one step of Undo, and to other
// views and programs. A piece of text and a colour, written as in a style sheet, can be dropped in
// a text that can be edited; files are the window's (ui/file_drop.h). Main loop only.
class ViewDrag {
public:
    // Both are borrowed: this object goes with the view, before the text.
    ViewDrag(GtkWidget* view, OwnText& text);
    ~ViewDrag() { drop(); }

    ViewDrag(const ViewDrag&) = delete;
    ViewDrag& operator=(const ViewDrag&) = delete;

    // Where it would be dropped now, to be shown; -1 when nothing is dragged over the view.
    int place() const { return place_; }

    // Whether something selected is at a point: a press there may begin a drag.
    bool on_selected(double x, double y) const;

    // For the tests, too: a text is dropped at a place, which moves what is dragged when it is
    // ours.
    bool put_down(int at, const std::string& what, bool moves);
    void begin_own(); // what is selected is dragged from here
    void end_own(bool take_away);

    void drop();

private:
    GdkDragAction over(GdkDrop* drop, double x, double y);
    void leave();
    static gboolean scroll_on(gpointer drag);

    GtkWidget* view_;
    OwnText& text_;
    int place_ = -1;
    double y_ = 0;
    guint timer_ = 0;
    // Where what is dragged from here is now; nothing when it is not whole any more. Letters that
    // came at one of its ends meanwhile, by typing, a paste or a reload, are not of it.
    std::optional<TextSelection> own_now() const;

    std::unique_ptr<FollowedRange> own_; // what is dragged from here
    std::string own_text_;               // its letters
    int own_length_ = 0;                 // and how many they are
};

} // namespace vermilion::ui
