// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Keeps programs that read the windows, such as a screen reader, from ending this one.

#pragma once

#include <gtk/gtk.h>

#include <map>

#include "gtkx/object_ptr.h"
#include "gtkx/signal.h"

namespace vermilion::ui {

// A reader asks GTK for the program's windows by number. When one has been hidden since it counted
// them, GTK 4.14 goes past the end of its list and answers with the last window there, also a
// hidden one; and that has no address on the accessibility bus, which ends the program. So the
// windows that are not shown get an address, too: those that are only made or hidden, like
// Settings and Find. The number asked for is then answered with a window that says it is hidden.
// From the start of the program to its end; main loop only.
class WindowAddresses {
public:
    WindowAddresses();
    ~WindowAddresses();

    WindowAddresses(const WindowAddresses&) = delete;
    WindowAddresses& operator=(const WindowAddresses&) = delete;

private:
    void look();
    void look_soon();

    gtkx::ObjectPtr<GListModel> windows_;
    gtkx::SignalConnection listed_;
    std::map<GtkWidget*, gtkx::SignalConnection> hidden_; // borrowed: those in windows_
    guint soon_ = 0;
};

} // namespace vermilion::ui
