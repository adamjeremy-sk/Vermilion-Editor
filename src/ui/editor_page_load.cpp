// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// The loads of a document's page: on another thread for a file that opens, in one go for one that
// is read again.

#include <memory>
#include <utility>

#include "core/diff_source.h"
#include "ui/editor_page.h"
#include "ui/own_view.h"

namespace vermilion::ui {

void EditorPage::load(const std::string& path, TextEncoding encoding, const ScanResult& scan) {
    begin_load(path, scan, encoding, false);
    load_apart(encoding, scan);
}

void EditorPage::load_apart(TextEncoding encoding, const ScanResult& scan) {
    loader_ = std::make_unique<DocumentLoader>(
        scan.bytes, encoding,
        DocumentLoader::Callbacks{[this](int percent) { callbacks_.load_progress(percent); },
                                  [this](const std::shared_ptr<LoadedText>& loaded) {
                                      take_loaded(*loaded);
                                      on_loaded(loaded->wrong.empty()
                                                    ? LoadOutcome::Loaded
                                                    : LoadOutcome::LoadedWithInvalidBytes);
                                  }},
        DocumentLoader::kProgressMs, text_->state());
}

void EditorPage::load_again(const std::string& path, TextEncoding encoding,
                            const ScanResult& scan) {
    begin_load(path, scan, encoding, !looks_->has_wrong());
    if (scan.bytes != nullptr && is_large(scan.bytes->size())) {
        load_apart(encoding, scan);
        return;
    }
    const std::shared_ptr<LoadedText> loaded =
        load_text_again(scan.bytes, encoding, text_->state());
    if (is_large(loaded->read.text->size()) || !loaded->wrong.empty()) {
        load_apart(encoding, scan);
        return;
    }
    at_once_ = true;
    take_loaded(*loaded);
    on_loaded(LoadOutcome::Loaded);
}

void EditorPage::begin_load(const std::string& path, const ScanResult& scan, TextEncoding encoding,
                            bool again) {
    load_times_ = LoadTimes{};
    load_times_.started_us = g_get_monotonic_time();
    ++loads_;
    again_ = again;
    drop_banner_answers(); // the bar itself goes when the text is there
    file_->begin_load(path, scan, encoding, again);
    own_view_set_editable(view_.get(), false);
    if (!again) {
        clearing_ = true;
        text_->load({});
        looks_->set_wrong({});
        clearing_ = false;
    }
}

// Escapes that stand for bytes must not be saved, and Undo or Redo would bring them back into a
// text that may be: from such a text and to one the history begins anew.
void EditorPage::take_loaded(const LoadedText& loaded) {
    file_->take_format(loaded.read);
    clearing_ = true;
    if (again_ && loaded.wrong.empty()) {
        text_->read_again(loaded.text);
    } else {
        text_->load_state(loaded.text);
    }
    looks_->set_wrong(loaded.wrong);
    clearing_ = false;
    if (!again_ || !loaded.wrong.empty()) {
        places_then_.clear(); // no Undo leads back
        places_now_ = {};
    }
    if (text_->epoch() != places_epoch_) {
        change_epoch();
    }
}

void EditorPage::finish_load(const std::string& path, bool read_only) {
    own_view_set_editable(view_.get(), !read_only);
    const std::int64_t language_started = g_get_monotonic_time();
    guess_language(path);
    load_times_.language_us = g_get_monotonic_time() - language_started;
    text_->select({0, 0});
    set_modified(false);
}

// Runs from the loader's own callback, which allows destroying the loader here, or at the end of
// load_again(). A load of checked bytes that ended well brings its baseline. The page's callback
// runs last, because it may destroy the page.
void EditorPage::on_loaded(LoadOutcome outcome) {
    load_times_.read_us = g_get_monotonic_time() - load_times_.started_us;
    loader_.reset();
    at_once_ = false;
    file_->loaded(outcome == LoadOutcome::Loaded);
    if (banner_->visible()) {
        leave_banner();
        banner_->hide_after_drawing();
    }
    const std::function<void(LoadOutcome)> loaded = callbacks_.loaded;
    loaded(outcome);
}

} // namespace vermilion::ui
