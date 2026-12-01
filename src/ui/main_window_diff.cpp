// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// MainWindow's comparisons of a document with its file on disk, shown in the diff window.

#include <optional>
#include <string>
#include <utility>

#include "core/diff_disk.h"
#include "ui/editor_page.h"
#include "ui/main_window.h"

namespace vermilion::ui {

void MainWindow::compare_with_disk() {
    std::optional<DocumentId> active = list_.active();
    if (active) {
        compare_document(*active);
    }
}

// The request keeps the document's id and the path it has now: every comparison of it (the first
// and each Refresh) takes the document's text and format afresh and reads that path, or gives
// nothing once the document is closed. The diff window is transient for this window and destroyed
// with it, so the launcher lets go of the request before this object is gone.
void MainWindow::compare_document(DocumentId id) {
    const DocumentRecord* record = list_.find(id);
    if (record == nullptr || record->path.empty() || tabs_.editor(id) == nullptr) {
        return;
    }
    std::string path = record->path;
    DiffLauncher::Request request;
    request.parent = window_;
    request.left_label = disk_label(record->title);
    request.right_label = editor_label(record->title);
    request.take = [this, id, path = std::move(path)]() -> std::optional<DiffRequest> {
        const DocumentRecord* now = list_.find(id);
        EditorPage* page = tabs_.editor(id);
        if (now == nullptr || page == nullptr) {
            return std::nullopt;
        }
        return disk_request(path, *now, page->text(), long_line_limit_);
    };
    diff_.compare(std::move(request));
}

} // namespace vermilion::ui
