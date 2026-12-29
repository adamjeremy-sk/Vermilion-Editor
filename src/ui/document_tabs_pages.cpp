// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The editor pages as DocumentEvents (flow/document_events.h) reaches them.

#include "ui/document_tabs.h"
#include "ui/editor_page.h"

namespace vermilion::ui {

std::optional<DocumentPages::Page> DocumentTabs::Pages::page(DocumentId id) const {
    const EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor == nullptr) {
        return std::nullopt;
    }
    return DocumentPages::Page{editor->busy(), editor->char_count(), editor->read_back(),
                               editor->edits(), editor->saves()};
}

std::optional<Baseline> DocumentTabs::Pages::baseline(DocumentId id) const {
    const EditorPage* editor = tabs_.editor(id); // borrowed
    return editor != nullptr ? editor->baseline_for_copy() : std::nullopt;
}

FilePlace DocumentTabs::Pages::place(DocumentId id) const {
    const EditorPage* editor = tabs_.editor(id); // borrowed
    return editor != nullptr ? editor->place() : FilePlace{};
}

DocumentPages::Loaded DocumentTabs::Pages::loaded(DocumentId id) const {
    const EditorPage* editor = tabs_.editor(id); // borrowed
    return editor != nullptr ? Loaded{editor->loaded_format(), editor->loaded_mixed()} : Loaded{};
}

void DocumentTabs::Pages::load(DocumentId id, const std::string& path, TextEncoding encoding,
                               const ScanResult& scan, bool at_once) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor == nullptr) {
        return;
    }
    if (at_once) {
        editor->load_again(path, encoding, scan);
    } else {
        editor->load(path, encoding, scan);
    }
}

void DocumentTabs::Pages::finish_load(DocumentId id, const std::string& path, bool read_only) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor != nullptr) {
        editor->finish_load(path, read_only);
    }
}

void DocumentTabs::Pages::set_locked(DocumentId id, bool locked) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor != nullptr) {
        editor->set_locked(locked);
    }
}

void DocumentTabs::Pages::mark_modified(DocumentId id) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor != nullptr) {
        editor->mark_modified();
    }
}

void DocumentTabs::Pages::note_file_mode(DocumentId id, unsigned mode) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor != nullptr) {
        editor->note_file_mode(mode);
    }
}

void DocumentTabs::Pages::keep_view(DocumentId id) {
    const EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor != nullptr) {
        views_[id] = editor->view_position();
    }
}

void DocumentTabs::Pages::know_base(DocumentId id, const FileStamp& stamp, FileText file,
                                    bool same) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor != nullptr) {
        editor->know_base(stamp, std::move(file), same);
    }
}

void DocumentTabs::Pages::keep_format(DocumentId id) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    if (editor != nullptr) {
        editor->keep_format();
    }
}

void DocumentTabs::Pages::restore_view(DocumentId id) {
    EditorPage* editor = tabs_.editor(id); // borrowed
    const auto view = views_.find(id);
    if (editor != nullptr && view != views_.end()) {
        editor->restore_view_position(view->second);
    }
    forget_view(id);
}

void DocumentTabs::Pages::refresh_tab(DocumentId id) {
    tabs_.refresh_tab(id);
}

} // namespace vermilion::ui
