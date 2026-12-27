// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The dialog of File > Open.

#pragma once

#include <gtk/gtk.h>

#include <functional>
#include <string>

#include "gtkx/async_guard.h"
#include "gtkx/object_ptr.h"

namespace vermilion::ui {

class OpenDialog {
public:
    struct Callbacks {
        std::function<void(const std::string&)> chosen; // the file's absolute path
        // The place chosen is no file of this computer: message and detail for a dialog.
        std::function<void(const std::string&, const std::string&)> error;
    };

    // parent is borrowed and must outlive this object, which closes an open dialog when it goes.
    OpenDialog(GtkWindow* parent, Callbacks callbacks);
    ~OpenDialog();

    OpenDialog(const OpenDialog&) = delete;
    OpenDialog& operator=(const OpenDialog&) = delete;

    void show();

private:
    static void on_chosen(GObject* source, GAsyncResult* result, gpointer ticket);

    GtkWindow* parent_; // borrowed
    Callbacks callbacks_;
    gtkx::ObjectPtr<GCancellable> cancellable_;
    gtkx::AsyncGuard<OpenDialog> guard_{this}; // last member: it goes first
};

} // namespace vermilion::ui
