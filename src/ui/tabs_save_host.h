// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The window's side of saving, closing and quitting: the pages through the tabs, and the dialogs.

#pragma once

#include <gtk/gtk.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "flow/save_host.h"
#include "gtkx/object_ptr.h"
#include "ui/document_tabs.h"

namespace vermilion::ui {

class TabsSaveHost : public SaveHost {
public:
    // parent and tabs are borrowed and must outlive this object, which closes an open Save As
    // dialog when it goes.
    TabsSaveHost(GtkWindow* parent, DocumentTabs& tabs);
    ~TabsSaveHost() override;

    TabsSaveHost(const TabsSaveHost&) = delete;
    TabsSaveHost& operator=(const TabsSaveHost&) = delete;

    std::optional<Page> page(DocumentId id) const override;
    void settle_typing(DocumentId id) override;
    std::size_t undecided(DocumentId id) const override;
    void save(DocumentId id, const std::string& path, const TextFormat& format,
              bool overwrite_changes, bool anywhere) override;
    void give_up_reopen(DocumentId id) override;
    void guess_language(DocumentId id, const std::string& path) override;
    void hide_banner(DocumentId id) override;
    void refresh_tab(DocumentId id) override;
    void select(DocumentId id) override;
    void close(DocumentId id) override;
    void ask(const std::string& message, const std::string& detail,
             const std::vector<std::string>& buttons, std::function<void(int)> on_answer) override;
    void choose_name(const DocumentRecord& record,
                     std::function<void(const std::string&)> chosen) override;
    void forget_recent(const std::string& path) override;

private:
    GtkWindow* parent_;                         // borrowed
    DocumentTabs& tabs_;                        // borrowed
    gtkx::ObjectPtr<GCancellable> cancellable_; // cancels an open Save As dialog
};

} // namespace vermilion::ui
