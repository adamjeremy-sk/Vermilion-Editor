// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The loads of a document's page: bit by bit for a file that opens, in one go for one that is read
// again.

#include <memory>
#include <utility>

#include "core/diff_source.h"
#include "core/text_codec.h"
#include "ui/code_view.h"
#include "ui/editor_page.h"

namespace vermilion::ui {

void EditorPage::load(const std::string& path, TextEncoding encoding, const ScanResult& scan) {
    begin_load(path, scan, encoding);
    loader_ = std::make_unique<DocumentLoader>(buffer_, scan.bytes, encoding, loader_callbacks());
    file_->take_format(loader_->read());
}

void EditorPage::load_at_once(const std::string& path, TextEncoding encoding,
                              const ScanResult& scan) {
    const EditorText read = text_for_editor(scan.bytes, encoding);
    const auto size = static_cast<gssize>(read.text->size());
    if (is_large(read.text->size()) || g_utf8_validate(read.text->data(), size, nullptr) == FALSE) {
        load(path, encoding, scan);
        return;
    }
    at_once_ = true;
    begin_load(path, scan, encoding);
    file_->take_format(read);
    gtk_text_buffer_set_text(buffer_, read.text->data(), static_cast<int>(size));
    on_loaded(DocumentLoader::Outcome::Loaded);
}

void EditorPage::begin_load(const std::string& path, const ScanResult& scan,
                            TextEncoding encoding) {
    load_times_ = LoadTimes{};
    load_times_.started_us = g_get_monotonic_time();
    ++loads_;
    drop_banner_answers(); // the bar itself goes when the text is there
    file_->begin_load(path, scan, encoding);
    gtk_text_view_set_editable(view_, FALSE);
    CodeView::of(GTK_WIDGET(view_)).arrival().forget(); // the place goes with the text
    gtk_text_buffer_begin_irreversible_action(buffer_);
    clearing_ = true;
    gtk_text_buffer_set_text(buffer_, "", 0);
    clearing_ = false;
}

DocumentLoader::Callbacks EditorPage::loader_callbacks() {
    return DocumentLoader::Callbacks{
        [this](int percent) { callbacks_.load_progress(percent); },
        [this](DocumentLoader::Outcome outcome) { on_loaded(outcome); }};
}

// The language is set only now: setting it before the load makes large files load many times
// slower.
void EditorPage::finish_load(const std::string& path, bool read_only) {
    GtkTextBuffer* text = buffer_;
    gtk_text_view_set_editable(view_, read_only ? FALSE : TRUE);
    const gint64 language_started = g_get_monotonic_time();
    guess_language(path);
    load_times_.language_us = g_get_monotonic_time() - language_started;
    GtkTextIter start;
    gtk_text_buffer_get_start_iter(text, &start);
    gtk_text_buffer_place_cursor(text, &start);
    gtk_text_buffer_set_modified(text, FALSE);
}

// Runs from the loader's own callback, which allows destroying the loader here, or at the end of
// load_at_once(). A load of checked
// bytes that ended well brings its baseline. The page's callback runs last, because it may destroy
// the page.
void EditorPage::on_loaded(DocumentLoader::Outcome outcome) {
    load_times_.read_us = g_get_monotonic_time() - load_times_.started_us;
    gtk_text_buffer_end_irreversible_action(buffer_);
    loader_.reset();
    at_once_ = false;
    file_->loaded(outcome == DocumentLoader::Outcome::Loaded);
    if (banner_->visible()) {
        leave_banner();
        banner_->hide_after_drawing();
    }
    const std::function<void(DocumentLoader::Outcome)> loaded = callbacks_.loaded;
    loaded(outcome);
}

} // namespace vermilion::ui
