// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Reaches the pages through the tabs, and shows the questions and the Save As dialog.

#include "ui/tabs_save_host.h"

#include <memory>
#include <utility>

#include "core/translate.h"
#include "gtkx/string.h"
#include "ui/close_dialog.h"
#include "ui/editor_page.h"
#include "ui/recent_forget.h"

namespace vermilion::ui {

namespace {

// What waits for the answer of a Save As dialog. The dialog always answers, also when it is
// cancelled, and the cancellable says whether the host is still there.
struct Choice {
    gtkx::ObjectPtr<GCancellable> cancellable;
    std::function<void(const std::string&)> chosen;
};

void on_chosen(GObject* source, GAsyncResult* result, gpointer data) {
    const std::unique_ptr<Choice> choice(static_cast<Choice*>(data));
    auto file = gtkx::ObjectPtr<GFile>::adopt(
        gtk_file_dialog_save_finish(GTK_FILE_DIALOG(source), result, nullptr));
    if (g_cancellable_is_cancelled(choice->cancellable.get()) != FALSE) {
        return;
    }
    choice->chosen(file ? gtkx::take_string(g_file_get_path(file.get())) : std::string());
}

} // namespace

TabsSaveHost::TabsSaveHost(GtkWindow* parent, DocumentTabs& tabs)
    : parent_(parent), tabs_(tabs),
      cancellable_(gtkx::ObjectPtr<GCancellable>::adopt(g_cancellable_new())) {}

TabsSaveHost::~TabsSaveHost() {
    g_cancellable_cancel(cancellable_.get());
}

std::optional<SaveHost::Page> TabsSaveHost::page(DocumentId id) const {
    const EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor == nullptr) {
        return std::nullopt;
    }
    Page page;
    page.saving = editor->saving();
    page.busy = editor->busy();
    page.loading = editor->loading() || editor->merging();
    page.modified = editor->modified();
    page.read_back = editor->read_back();
    page.edits = editor->edits();
    return page;
}

void TabsSaveHost::settle_typing(DocumentId id) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor != nullptr) {
        editor->settle_typing();
    }
}

std::size_t TabsSaveHost::undecided(DocumentId id) const {
    const EditorPage* editor = tabs_.editor(id); // borrowed
    return editor != nullptr ? editor->undecided() : 0;
}

void TabsSaveHost::save(DocumentId id, const std::string& path, const TextFormat& format,
                        bool overwrite_changes, bool anywhere) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor != nullptr) {
        editor->save(path, format, overwrite_changes, anywhere);
    }
}

void TabsSaveHost::give_up_reopen(DocumentId id) {
    tabs_.give_up_reopen(id);
}

void TabsSaveHost::guess_language(DocumentId id, const std::string& path) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor != nullptr) {
        editor->guess_language(path);
    }
}

void TabsSaveHost::hide_banner(DocumentId id) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor != nullptr) {
        editor->hide_banner();
    }
}

void TabsSaveHost::refresh_tab(DocumentId id) {
    tabs_.refresh_tab(id);
}

void TabsSaveHost::select(DocumentId id) {
    tabs_.select(id);
}

void TabsSaveHost::close(DocumentId id) {
    tabs_.close(id);
}

void TabsSaveHost::ask(const std::string& message, const std::string& detail,
                       const std::vector<std::string>& buttons,
                       std::function<void(int)> on_answer) {
    ui::ask(parent_, message, detail, buttons, std::move(on_answer));
}

// Full references from _new (not floating); save() keeps its own while the dialog is shown.
void TabsSaveHost::choose_name(const DocumentRecord& record,
                               std::function<void(const std::string&)> chosen) {
    auto dialog = gtkx::ObjectPtr<GtkFileDialog>::adopt(gtk_file_dialog_new());
    gtk_file_dialog_set_title(dialog.get(), tr("Save As"));
    gtk_file_dialog_set_modal(dialog.get(), TRUE);
    if (record.path.empty()) {
        // An untitled document is offered in the home folder. g_get_home_dir() is borrowed.
        auto home = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_path(g_get_home_dir()));
        gtk_file_dialog_set_initial_folder(dialog.get(), home.get());
        gtk_file_dialog_set_initial_name(dialog.get(), record.title.c_str());
    } else {
        auto file = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_path(record.path.c_str()));
        gtk_file_dialog_set_initial_file(dialog.get(), file.get());
    }
    auto choice = std::make_unique<Choice>(Choice{cancellable_, std::move(chosen)});
    gtk_file_dialog_save(dialog.get(), parent_, cancellable_.get(), &on_chosen, choice.release());
}

void TabsSaveHost::forget_recent(const std::string& path) {
    forget_recent_file(path);
}

} // namespace vermilion::ui
