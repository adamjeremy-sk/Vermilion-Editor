// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Shows GTK's file dialog and hands the path on.

#include "ui/open_dialog.h"

#include <utility>

#include "core/shown_name.h"
#include "core/translate.h"
#include "gtkx/string.h"

namespace vermilion::ui {

// Full reference from _new (not floating).
OpenDialog::OpenDialog(GtkWindow* parent, Callbacks callbacks)
    : parent_(parent), callbacks_(std::move(callbacks)),
      cancellable_(gtkx::ObjectPtr<GCancellable>::adopt(g_cancellable_new())) {}

OpenDialog::~OpenDialog() {
    g_cancellable_cancel(cancellable_.get());
}

// Full reference from _new (not floating); open() keeps its own while the dialog is shown.
void OpenDialog::show() {
    auto dialog = gtkx::ObjectPtr<GtkFileDialog>::adopt(gtk_file_dialog_new());
    gtk_file_dialog_set_title(dialog.get(), tr("Open"));
    gtk_file_dialog_set_modal(dialog.get(), TRUE);
    // The dialog starts in the home folder, not in "Recent". g_get_home_dir() is borrowed.
    auto home = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_path(g_get_home_dir()));
    gtk_file_dialog_set_initial_folder(dialog.get(), home.get());
    gtk_file_dialog_open(dialog.get(), parent_, cancellable_.get(), &OpenDialog::on_chosen,
                         guard_.ticket());
}

// A dismissed dialog (Cancel, Escape) is not an error. A location without a local path (a
// remote location) cannot be opened yet.
void OpenDialog::on_chosen(GObject* source, GAsyncResult* result, gpointer ticket) {
    auto file = gtkx::ObjectPtr<GFile>::adopt(
        gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source), result, nullptr));
    OpenDialog* self = gtkx::AsyncGuard<OpenDialog>::take(ticket);
    if (self == nullptr || !file) {
        return;
    }
    const std::string path = gtkx::take_string(g_file_get_path(file.get()));
    if (path.empty()) {
        const std::string name = shown_name(gtkx::take_string(g_file_get_parse_name(file.get())));
        self->callbacks_.error(fill(tr("Could not open “{title}”"), {{"title", name}}),
                               tr("Only files on this computer can be opened."));
        return;
    }
    self->callbacks_.chosen(path);
}

} // namespace vermilion::ui
