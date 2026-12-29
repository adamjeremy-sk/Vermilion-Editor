// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Edits, loads, saves and changes on disk, as they reach the list of documents, crash recovery and
// the window.

#include "flow/document_events.h"

#include <limits>
#include <utility>

#include "core/diff_source.h"
#include "core/file_hash.h"
#include "core/open_messages.h"
#include "core/reload_format.h"
#include "core/save_messages.h"
#include "core/translate.h"

namespace vermilion {

DocumentEvents::DocumentEvents(DocumentList& list, DocumentPages& pages, Callbacks callbacks)
    : list_(list), pages_(pages), callbacks_(std::move(callbacks)) {}

void DocumentEvents::placed(DocumentId id, const FilePlace& place) {
    if (observer_ != nullptr) {
        observer_->document_place(id, place);
    }
}

void DocumentEvents::at_risk(DocumentId id, std::function<void()> go_on) {
    if (observer_ != nullptr) {
        observer_->document_at_risk(id, std::move(go_on));
    } else {
        go_on();
    }
}

void DocumentEvents::closing(DocumentId id) {
    if (observer_ != nullptr) {
        observer_->document_closing(id);
    }
    first_loads_.erase(id);
    reloads_.erase(id);
    reopens_.erase(id);
    waiting_.erase(id);
    reading_.erase(id);
}

void DocumentEvents::on_modified(DocumentId id, bool modified) {
    if (!pages_.page(id)) {
        return;
    }
    list_.set_modified(id, modified);
    if (observer_ != nullptr) {
        observer_->document_modified(id, modified);
    }
    pages_.refresh_tab(id);
    callbacks_.changed();
}

void DocumentEvents::on_load_progress(DocumentId id, int percent) {
    const DocumentRecord* record = list_.find(id);
    const auto first = first_loads_.find(id);
    if (record != nullptr && (first == first_loads_.end() || !first->second)) {
        callbacks_.message(loading_message(record->title, percent));
    }
}

// A load with bytes that cannot be shown leaves its tab read-only. Every load is of checked bytes
// and brings its baseline (F1), which is reported at the end without reading the file.
void DocumentEvents::on_loaded(DocumentId id, bool all_shown) {
    const DocumentRecord* record = list_.find(id);
    if (!pages_.page(id) || record == nullptr) {
        return;
    }
    const auto first = first_loads_.find(id);
    const bool first_load = first != first_loads_.end();
    const bool quiet = first_load && first->second;
    if (first_load) {
        first_loads_.erase(first);
    }
    if (!all_shown) {
        list_.set_read_only(id, true);
    }
    // Counted in the encoding that the file was read in, which after Reopen as is another one than
    // the first look at the file took.
    const DocumentPages::Loaded loaded = pages_.loaded(id);
    TextFormat format = loaded.format;
    format.encoding = record->format.encoding;
    list_.set_format(id, format, loaded.mixed_line_endings);
    pages_.finish_load(id, record->path, record->read_only);
    list_.set_modified(id, false);
    pages_.refresh_tab(id);
    std::string line = loaded_message(*record);
    const auto pending = reloads_.find(id);
    if (pending != reloads_.end()) {
        pages_.restore_view(id);
        line = pending->second;
        reloads_.erase(pending);
    }
    if (!quiet) {
        callbacks_.message(line);
    }
    if (first_load && callbacks_.opened) {
        callbacks_.opened(id);
    }
    callbacks_.changed();
    report_baseline(id);
}

void DocumentEvents::on_save_begun(DocumentId id) {
    const DocumentRecord* record = list_.find(id);
    if (record != nullptr) {
        callbacks_.message(saving_message(record->title));
    }
}

// The length is read here, once per edit: the buffer keeps its character count.
void DocumentEvents::on_edited(DocumentId id) {
    if (callbacks_.edited) {
        callbacks_.edited();
    }
    const std::optional<DocumentPages::Page> page = pages_.page(id);
    if (page && observer_ != nullptr) {
        observer_->document_edited(id, page->characters);
    }
}

// Runs inside the page's own save callback, so the page still exists. The receiver of the save is
// told before anyone looks at the file. A save that went wrong leaves the document as it was:
// edited, with its recovery copy.
void DocumentEvents::on_saved(DocumentId id, DocumentSaver::Outcome outcome,
                              const std::string& error) {
    if (outcome == DocumentSaver::Outcome::Saved || outcome == DocumentSaver::Outcome::NotKept) {
        // The file is written again, so it is no longer gone.
        list_.set_deleted_on_disk(id, false);
    }
    if (outcome == DocumentSaver::Outcome::Saved && observer_ != nullptr) {
        observer_->document_saved(id);
        const DocumentRecord* record = list_.find(id);
        if (record != nullptr && record->modified) {
            on_edited(id); // typed while the file was read back: it needs a copy of its own
        }
    }
    callbacks_.saved(id, outcome, error);
    if (outcome != DocumentSaver::Outcome::ChangedOnDisk) {
        report_baseline(id);
    } else if (callbacks_.settled) {
        callbacks_.settled(id);
    }
}

// The page reports the time of the baseline that its load or its save brought; nothing is reported
// for a page that is gone. A save that brought none (its file is not read back yet, or cannot be)
// has no time.
void DocumentEvents::report_baseline(DocumentId id) {
    if (!pages_.page(id)) {
        return;
    }
    baseline_moved(id);
    if (observer_ != nullptr) {
        observer_->document_place(id, pages_.place(id));
    }
    reopen_waiting(id);
    if (callbacks_.settled) {
        callbacks_.settled(id);
    }
}

void DocumentEvents::baseline_moved(DocumentId id) {
    if (observer_ == nullptr || !pages_.page(id)) {
        return;
    }
    const std::optional<Baseline> baseline = pages_.baseline(id);
    std::optional<CopyVersion> version;
    if (baseline) {
        version = CopyVersion(version_of(baseline->stamp), baseline->made_from);
    }
    observer_->document_synced(id, version);
}

void DocumentEvents::on_other_version(DocumentId id) {
    baseline_moved(id);
    if (observer_ != nullptr && pages_.page(id)) {
        observer_->document_place(id, pages_.place(id));
    }
}

DocumentFormat DocumentEvents::format(DocumentId id) const {
    const DocumentRecord* record = list_.find(id);
    return record != nullptr
               ? DocumentFormat{record->format, record->mixed_line_endings, record->encoding_chosen}
               : DocumentFormat{};
}

void DocumentEvents::on_format_back(DocumentId id, const DocumentFormat& format) {
    list_.set_format(id, format.format, format.mixed_line_endings);
    list_.set_encoding_chosen(id, format.encoding_chosen);
    callbacks_.changed();
}

void DocumentEvents::note_file_mode(DocumentId id, unsigned mode) {
    if (!pages_.page(id) || pages_.place(id).mode == static_cast<mode_t>(mode)) {
        return;
    }
    pages_.note_file_mode(id, mode);
    if (observer_ != nullptr) {
        observer_->document_place(id, pages_.place(id));
    }
}

void DocumentEvents::on_read_back_late(DocumentId id) {
    if (!pages_.page(id)) {
        return;
    }
    if (pages_.page(id)->read_back != ReadBack::Unreadable) {
        list_.set_deleted_on_disk(id, false); // as at the end of a save in time
        pages_.refresh_tab(id);
        callbacks_.changed();
    }
    report_baseline(id);
    if (callbacks_.read_back_late) {
        callbacks_.read_back_late(id);
    }
}

bool DocumentEvents::reload(DocumentId id, const ScanResult& scan, const std::string& message) {
    const std::optional<DocumentPages::Page> page = pages_.page(id);
    const DocumentRecord* record = list_.find(id);
    if (!page || record == nullptr || record->path.empty() || page->busy || list_.held(id)) {
        return false;
    }
    const std::string path = record->path;
    const ReloadFormat next =
        reload_format(record->format, record->mixed_line_endings, record->encoding_chosen, scan);
    pages_.keep_format(id);
    list_.set_format(id, next.format, next.mixed_line_endings);
    // With a chosen encoding on_loaded() decides, by whether every byte can be shown.
    list_.set_read_only(id, scan.binary && !record->encoding_chosen);
    list_.set_deleted_on_disk(id, false);
    list_.set_target(id, scan.target);
    reloads_[id] = message;
    pages_.keep_view(id);
    if (observer_ != nullptr) {
        observer_->document_reloading(id);
    }
    pages_.load(id, path, next.format.encoding, scan, true);
    pages_.refresh_tab(id);
    callbacks_.changed();
    return true;
}

void DocumentEvents::mark_modified(DocumentId id) {
    pages_.mark_modified(id);
}

void DocumentEvents::note_deleted_on_disk(DocumentId id) {
    const std::optional<DocumentPages::Page> page = pages_.page(id);
    if (!page) {
        return;
    }
    pages_.refresh_tab(id);
    if (observer_ != nullptr) {
        observer_->document_deleted_on_disk(id, page->characters);
    }
    callbacks_.changed();
}

void DocumentEvents::note_lock() {
    callbacks_.changed();
}

void DocumentEvents::note_back_on_disk(DocumentId id) {
    if (!pages_.page(id)) {
        return;
    }
    pages_.refresh_tab(id);
    callbacks_.changed();
}

void DocumentEvents::read_base(DocumentId id, std::optional<KeptHash> content) {
    const DocumentRecord* record = list_.find(id);
    if (!pages_.page(id) || record == nullptr || record->path.empty()) {
        return;
    }
    reopens_[id] = std::make_unique<FileProbe>(
        record->path,
        FileProbe::Callbacks{[](int) {},
                             [this, id, content](const FileProbe::Result& result) {
                                 on_base_probed(id, content, result);
                             }},
        FileProbe::kProgressMs, std::function<void()>(), kDiffMaxBytes);
}

// A text in another encoding than the file has now is one that nobody else's version compares to.
void DocumentEvents::on_base_probed(DocumentId id, std::optional<KeptHash> content,
                                    const FileProbe::Result& result) {
    struct Read {
        DiffSide side;
        bool same = false;
    };
    const FileProbe::Result probed = result; // the probe goes
    reopens_.erase(id);
    if (!probed.ok || probed.changed || probed.scan.bytes == nullptr) {
        return;
    }
    bases_.run<Read>(
        [bytes = probed.scan.bytes, content](const CancelCheck&) {
            Read read{side_from_file(*bytes, std::numeric_limits<std::uint64_t>::max())};
            if (content) {
                StreamHasher hasher(content->key);
                hasher.update(bytes->data(), bytes->size());
                read.same = hasher.digest() == content->hash;
            }
            return read;
        },
        [this, id, stamp = file_stamp(probed.scan)](Read read) {
            const DocumentRecord* record = list_.find(id);
            if (record == nullptr) {
                return;
            }
            FileText file;
            if (read.side.problem == SideProblem::None &&
                read.side.format.encoding == record->format.encoding) {
                file.format = read.side.format;
                file.text = std::make_shared<const std::string>(std::move(read.side.text));
            }
            pages_.know_base(id, stamp, std::move(file), read.same);
            baseline_moved(id);
            if (callbacks_.look_again) {
                callbacks_.look_again(id); // a bar may tell of a change that is none
            }
        },
        BackgroundPriority::Normal);
}

// The page is locked while the probe reads, so the text the reopen replaces cannot be edited in
// the meantime.
void DocumentEvents::reopen(DocumentId id, TextEncoding encoding) {
    const std::optional<DocumentPages::Page> page = pages_.page(id);
    const DocumentRecord* record = list_.find(id);
    if (!page || record == nullptr || record->path.empty() || page->busy) {
        return;
    }
    const Reopen wish{encoding, page->edits, record->save_wishes, record->needs_save()};
    pages_.set_locked(id, true);
    reading_.insert(id);
    reopens_[id] = std::make_unique<FileProbe>(
        record->path,
        FileProbe::Callbacks{[](int) {},
                             [this, id, wish](const FileProbe::Result& result) {
                                 on_reopen_probed(id, wish, result);
                             }},
        FileProbe::kProgressMs, std::function<void()>(), FileProbe::kAnySize, 0, encoding);
    callbacks_.changed();
}

// Runs from the probe's own callback, which allows destroying the probe here: the result is copied
// first. A probe that failed changes nothing but the lock and says why.
void DocumentEvents::on_reopen_probed(DocumentId id, const Reopen& asked,
                                      const FileProbe::Result& result) {
    const FileProbe::Result probed = result;
    const Reopen wish = asked;
    reopens_.erase(id);
    reading_.erase(id);
    const DocumentRecord* record = list_.find(id);
    if (!pages_.page(id) || record == nullptr) {
        return;
    }
    if (!probed.ok) {
        pages_.set_locked(id, false);
        const std::string title = record->title;
        callbacks_.message(fill(tr("Could not reopen “{title}”."), {{"title", title}}));
        callbacks_.load_failed(fill(tr("Could not reopen “{title}”"), {{"title", title}}),
                               probed.error);
        callbacks_.changed();
        return;
    }
    const auto go_on = [this, id, wish, scan = probed.scan](bool yes) {
        if (!pages_.page(id)) {
            return; // closed meanwhile
        }
        pages_.set_locked(id, false);
        if (yes) {
            reopen_with(id, wish, scan);
        } else {
            callbacks_.changed();
        }
    };
    if (list_.held(id)) {
        go_on(true); // to wait: no second question over the first
    } else if (callbacks_.may_reopen) {
        callbacks_.may_reopen(id, probed.scan, go_on);
    } else {
        go_on(true);
    }
}

// The page is unlocked: the answer of a question may be a save.
void DocumentEvents::reopen_with(DocumentId id, const Reopen& wish, const ScanResult& scan) {
    if (list_.held(id)) {
        waiting_[id] = wish;
        callbacks_.changed();
        return;
    }
    if (!still_wanted(id, wish)) {
        return;
    }
    const DocumentRecord* record = list_.find(id);
    TextFormat format = record->format;
    format.encoding = wish.encoding;
    list_.set_format(id, format, record->mixed_line_endings);
    // Read-only again only if this encoding also leaves bytes that cannot be shown (on_loaded).
    list_.set_read_only(id, false);
    list_.set_encoding_chosen(id, true);
    if (observer_ != nullptr) {
        observer_->document_reloading(id);
    }
    pages_.load(id, record->path, wish.encoding, scan, false);
    callbacks_.changed();
}

void DocumentEvents::give_up_reopen(DocumentId id) {
    waiting_.erase(id);
    if (reading_.erase(id) != 0) {
        reopens_.erase(id);
        pages_.set_locked(id, false);
    }
}

void DocumentEvents::reopen_waiting(DocumentId id) {
    const auto found = waiting_.find(id);
    const std::optional<DocumentPages::Page> page = pages_.page(id);
    const DocumentRecord* record = list_.find(id);
    if (found == waiting_.end() || !page || record == nullptr || page->busy || list_.held(id)) {
        return;
    }
    const Reopen wish = found->second;
    waiting_.erase(found);
    if (still_wanted(id, wish)) {
        reopen(id, wish.encoding);
    }
}

// Right before the text goes: a text that is in no file by now (Keep mine, a file that was deleted)
// is another matter than the one that the person has asked for, and so is a later save.
bool DocumentEvents::still_wanted(DocumentId id, const Reopen& wish) {
    const DocumentPages::Page page = *pages_.page(id);
    const DocumentRecord* record = list_.find(id);
    if (page.edits == wish.edits && record->save_wishes == wish.saves &&
        (wish.only_here || !record->needs_save())) {
        return true;
    }
    callbacks_.message(fill(tr("Could not reopen “{title}”."), {{"title", record->title}}));
    callbacks_.changed();
    return false;
}

} // namespace vermilion
