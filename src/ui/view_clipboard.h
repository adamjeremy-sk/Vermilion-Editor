// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Cut, Copy, Paste and the middle button in a view of our own text.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <list>
#include <memory>
#include <utility>
#include <vector>

#include "flow/late_paste.h"
#include "gtkx/object_ptr.h"
#include "text/own_text.h"

namespace vermilion::ui {

// As plain text. Lines that are folded away are not copied: nobody sees that they are selected. A
// text that comes late goes where it was asked for (flow/late_paste.h); who listens for missed
// pastes (ui/clipboard_reader.h) hears of one that does not come. Main loop only.
class ViewClipboard {
public:
    // Both are borrowed: this object goes with the view, before the text.
    ViewClipboard(GtkWidget* view, OwnText& text);
    ~ViewClipboard() { drop(); }

    ViewClipboard(const ViewClipboard&) = delete;
    ViewClipboard& operator=(const ViewClipboard&) = delete;

    void copy() const;
    // In a text that is only read it copies.
    void cut();
    void paste();
    // Takes what is selected away.
    void remove();
    // What is selected goes to the desktop, for the middle button of the mouse. With nothing
    // selected the desktop keeps what it has.
    void tell_primary();

    // Whether a line is given away when it is selected; instead of the rule about folds.
    void set_given(std::function<bool(int line)> given) { given_ = std::move(given); }

    // What is selected, to be given away.
    gtkx::ObjectPtr<GdkContentProvider> selected() const;

    void drop();

private:
    std::vector<PlaceRange> parts() const;
    bool editable() const;
    void paste_from(GdkClipboard* clipboard, int at);
    void middle_click(double x, double y);

    std::function<bool(int line)> given_;

    GtkWidget* view_;
    OwnText& text_;
    std::list<std::shared_ptr<LatePaste>> waiting_;
    gtkx::ObjectPtr<GdkContentProvider> primary_; // what the desktop was told last
};

} // namespace vermilion::ui
