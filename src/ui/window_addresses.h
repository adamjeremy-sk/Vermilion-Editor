// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Keeps programs that read the windows, such as a screen reader, from ending this one.

#pragma once

#include <gtk/gtk.h>

#include "gtkx/object_ptr.h"
#include "gtkx/signal.h"

namespace vermilion::ui {

// A reader asks GTK for the program's windows by number. When one has been hidden since it counted
// them, GTK 4.14 goes past the end of its list and answers with the last window there, also a
// hidden one; and that has no address on the accessibility bus, which ends the program. So the
// windows that are not shown get an address, too: those that are only made or hidden, like
// Settings and Find. The number asked for is then answered with a window that says it is hidden.
// They get it once they are not realized either: of a realized one GTK then says that it was
// removed from the program, in words that make libatspi forget the whole program, and a screen
// reader says nothing more. From the start of the program to its end; main loop only.
class WindowAddresses {
public:
    WindowAddresses();
    ~WindowAddresses();

    WindowAddresses(const WindowAddresses&) = delete;
    WindowAddresses& operator=(const WindowAddresses&) = delete;

private:
    static void on_unmapped(GtkWidget* window, gpointer);
    void look();
    void look_soon();

    gtkx::ObjectPtr<GListModel> windows_;
    gtkx::SignalConnection listed_;
    guint soon_ = 0;
    static WindowAddresses* there_; // the one there is: a window may outlive it
};

} // namespace vermilion::ui
