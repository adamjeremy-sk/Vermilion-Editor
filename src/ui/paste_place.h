// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Where a pasted text goes that is still on its way.

#pragma once

#include <gtk/gtk.h>

#include <string>
#include <utility>
#include <vector>

#include "gtkx/object_ptr.h"
#include "gtkx/signal.h"

namespace vermilion::ui {

// Settled when the text is asked for: a place, or what is selected around it, which the text
// replaces. What is typed, selected or moved to meanwhile comes after it, as if it had come at
// once: of the text only the characters that were selected then are replaced, never one that came
// in between them since. The view may go before the text comes. Main loop only.
class PastePlace {
public:
    PastePlace(GtkTextView* view, const GtkTextIter& at);
    ~PastePlace();
    PastePlace(const PastePlace&) = delete;
    PastePlace& operator=(const PastePlace&) = delete;

    // The text has come. A step of Undo of its own; nothing in a text that is read-only. False when
    // it could be edited when the paste was asked for and cannot be now, as while it is read again.
    bool put_in(const std::string& text);

private:
    using Mark = gtkx::ObjectPtr<GtkTextMark>;
    // A run of the characters to replace: what is typed at either end of it stays outside.
    using Run = std::pair<Mark, Mark>;

    void keep_out(const GtkTextIter& typed_at);
    void about_to_go(const GtkTextIter& from, const GtkTextIter& until);
    // Those that were asked for later and stand at the same place go behind what was put in there.
    void push_later(const GtkTextIter& from, const GtkTextIter& until) const;

    GWeakRef view_;
    Mark at_; // stays before what is typed at it
    std::vector<Run> runs_;
    gtkx::SignalConnection inserted_;
    gtkx::SignalConnection deleted_;
    bool editable_;
    // The file was read again: no place in the old text says anything of the new one, and the text
    // goes to the cursor, which was put back to where it had been.
    bool replaced_ = false;
};

} // namespace vermilion::ui
