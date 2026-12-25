// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The loads of a document's page: bit by bit for a file that opens, in one go for one that is read
// again.

#include <memory>
#include <optional>
#include <utility>

#include "core/diff_source.h"
#include "core/external_change.h"
#include "core/text_codec.h"
#include "ui/editor_page.h"

namespace vermilion::ui {

// The baseline of the checked bytes waits for the end of the load: a load that fails leaves the
// page without one.
void EditorPage::load(const std::string& path, TextEncoding encoding, const ScanResult& scan) {
    begin_load(path, scan, encoding);
    loader_ = std::make_unique<DocumentLoader>(buffer_, file_.get(), scan.bytes, encoding,
                                               loader_callbacks());
    take_format(loader_->read());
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
    take_format(read);
    gtk_text_buffer_set_text(GTK_TEXT_BUFFER(buffer_), read.text->data(), static_cast<int>(size));
    on_loaded(DocumentLoader::Outcome::Loaded, std::string());
}

void EditorPage::take_format(const EditorText& read) {
    loading_format_.bom = read.bom;
    loading_format_.line_ending = majority_line_ending(read.endings, loading_format_.line_ending);
    loaded_mixed_ = has_mixed_line_endings(read.endings);
    loaded_verbatim_ = read.verbatim;
}

// Full references from _new (not floating); the source file stays with the page for saving.
void EditorPage::begin_load(const std::string& path, const ScanResult& scan,
                            TextEncoding encoding) {
    load_times_ = LoadTimes{};
    load_times_.started_us = g_get_monotonic_time();
    ++loads_;
    drop_banner_answers(); // the bar itself goes when the text is there
    file_ = gtkx::ObjectPtr<GtkSourceFile>::adopt(gtk_source_file_new());
    auto location = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_path(path.c_str()));
    gtk_source_file_set_location(file_.get(), location.get());
    baseline_.reset();
    forget_read_back();
    in_no_file_ = false;
    file_text_.reset();
    set_merge_base(FileText{});
    before_merge_.reset();
    loading_baseline_ = Baseline{path, file_stamp(scan)};
    loading_format_ = scan.format;
    loading_format_.encoding = encoding;
    file_mode_ = scan.mode != 0 ? std::optional<mode_t>(scan.mode) : std::nullopt;
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view_), FALSE);
    gtk_text_buffer_begin_irreversible_action(GTK_TEXT_BUFFER(buffer_));
    clearing_ = true;
    gtk_text_buffer_set_text(GTK_TEXT_BUFFER(buffer_), "", 0);
    clearing_ = false;
}

DocumentLoader::Callbacks EditorPage::loader_callbacks() {
    return DocumentLoader::Callbacks{
        [this](int percent) { callbacks_.load_progress(percent); },
        [this](DocumentLoader::Outcome outcome, const std::string& error) {
            on_loaded(outcome, error);
        }};
}

// The language is set only now: setting it before the load makes large files load many times
// slower.
void EditorPage::finish_load(const std::string& path, bool read_only) {
    GtkTextBuffer* text = GTK_TEXT_BUFFER(buffer_);
    gtk_text_view_set_editable(GTK_TEXT_VIEW(view_), read_only ? FALSE : TRUE);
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
void EditorPage::on_loaded(DocumentLoader::Outcome outcome, const std::string& error) {
    load_times_.read_us = g_get_monotonic_time() - load_times_.started_us;
    gtk_text_buffer_end_irreversible_action(GTK_TEXT_BUFFER(buffer_));
    loader_.reset();
    at_once_ = false;
    if (outcome != DocumentLoader::Outcome::Failed && loading_baseline_) {
        baseline_ = std::move(loading_baseline_);
        // Where the file's bytes are the text, their hash is known already.
        const bool as_bytes = outcome == DocumentLoader::Outcome::Loaded && loaded_verbatim_;
        file_text_ = as_bytes ? TextMark{gtk_text_buffer_get_char_count(GTK_TEXT_BUFFER(buffer_)),
                                         baseline_->stamp.hash.value_or(0)}
                              : text_mark();
        // A text of more characters has more bytes still, and set_merge_base() would drop it.
        if (outcome == DocumentLoader::Outcome::Loaded && char_count() <= kDiffMaxBytes) {
            set_merge_base(FileText{std::make_shared<const std::string>(text()), loading_format_});
        }
    }
    loading_baseline_.reset();
    if (banner_->visible()) {
        leave_banner();
        banner_->hide_after_drawing();
    }
    std::function<void(DocumentLoader::Outcome, const std::string&)> loaded = callbacks_.loaded;
    loaded(outcome, error);
}

} // namespace vermilion::ui
