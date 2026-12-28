// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What loads, edits, Undos and merges mean for what is known of the file.

#include "flow/document_file.h"

#include <algorithm>
#include <utility>

#include "core/diff_source.h"
#include "core/external_change.h"
#include "core/file_hash.h"

namespace vermilion {

DocumentFile::DocumentFile(DocumentText& text, Callbacks callbacks)
    : text_(text), callbacks_(std::move(callbacks)), epoch_(text_.epoch()), newest_(epoch_),
      file_text_(text_.state()) {}

void DocumentFile::begin_load(const std::string& path, const ScanResult& scan,
                              TextEncoding encoding, bool again) {
    if (!again) {
        forget_epochs();
    } else {
        keep_epoch();
    }
    location_ = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_path(path.c_str()));
    baseline_.reset();
    forget_read_back();
    in_no_file_ = false;
    file_text_.reset();
    set_merge_base(FileText{});
    before_merge_.reset();
    loading_baseline_ = Baseline{path, file_stamp(scan)};
    loading_format_ = scan.format;
    loading_format_.encoding = encoding;
    place_ = FilePlace{scan.target, std::nullopt};
    note_mode(scan.mode);
}

void DocumentFile::take_format(const EditorText& read) {
    loading_format_.bom = read.bom;
    loading_format_.line_ending = majority_line_ending(read.endings, loading_format_.line_ending);
    loaded_mixed_ = has_mixed_line_endings(read.endings);
}

void DocumentFile::loaded(bool whole) {
    if (!whole) {
        forget_epochs(); // the history began anew
    }
    now_of_epoch(text_.epoch());
    epochs_.erase(epoch_);
    if (loading_baseline_) {
        baseline_ = std::move(loading_baseline_);
        file_text_ = text_.state();
        if (whole && file_text_->bytes() <= kDiffMaxBytes) { // or else it is not merged
            set_merge_base(
                FileText{std::make_shared<const std::string>(file_text_->all()), loading_format_});
        }
    }
    loading_baseline_.reset();
}

void DocumentFile::now_of_epoch(std::uint64_t epoch) {
    epoch_ = epoch;
    newest_ = std::max(newest_, epoch);
}

void DocumentFile::keep_epoch() {
    epochs_[epoch_] = Epoch{baseline_, merge_base_, before_merge_};
}

void DocumentFile::forget_epochs() {
    epochs_.clear();
    saved_.reset();
}

// A save that wrote the file, and knows it: whatever Undo brings back, the file is the document's.
void DocumentFile::saved_for_all_epochs(std::optional<Baseline> baseline, FileText base) {
    epochs_.clear();
    saved_ = Epoch{std::move(baseline), std::move(base), std::nullopt};
    saved_newest_ = newest_;
}

// As look_behind_merge(): during a save nothing is known yet, and end_save() comes here again.
bool DocumentFile::look_behind_reload() {
    const std::uint64_t now = text_.epoch();
    if (now == epoch_ || saving()) {
        return false;
    }
    keep_epoch();
    now_of_epoch(now);
    Epoch then;
    const auto found = epochs_.find(now);
    if (found != epochs_.end()) {
        then = std::move(found->second);
        epochs_.erase(found);
    } else if (saved_ && now <= saved_newest_) {
        then = *saved_;
    }
    if (!then.baseline && baseline_) { // nobody knows: no file is as it was, and a save asks
        then.baseline = Baseline{baseline_->path, FileStamp{}};
        then.baseline->stamp.mtime_us = 1; // long ago
    }
    baseline_ = std::move(then.baseline);
    merge_base_ = in_no_file_ ? FileText{} : std::move(then.base);
    before_merge_ = std::move(then.before_merge);
    if (callbacks_.undone_after_merge) {
        callbacks_.undone_after_merge();
    }
    return true;
}

bool DocumentFile::typed_while_saving(bool modified) {
    if (!saving() || !modified || modified_before_save_) {
        return false;
    }
    modified_before_save_ = true;
    return true;
}

void DocumentFile::undone() {
    undone_since_written_ = true;
    undone_while_saving_ = undone_while_saving_ || saving();
    look_behind_merge();
}

// The buffer's own flag cannot be believed after an Undo: GTK 4.14 keeps with each edit whether the
// text was modified then, and joins edits without regard to a save between them, so that text which
// an Undo brought back, and which no file holds, came out as saved and was closed without a
// question. The text itself decides.
bool DocumentFile::settle_after_history() {
    // While a save writes, the text that the file will have is known only at its end (end_save()).
    const bool modified =
        in_no_file_ || writing() || !file_text_ || !same_text(text_.state(), *file_text_);
    text_.set_modified(modified);
    if (saving()) {
        modified_before_save_ = modified; // what end_save() compares with
    }
    return modified;
}

// After a good save: an edit made while the file was read back may have been undone since.
void DocumentFile::settle_modified() {
    if (text_.modified() && file_text_ && same_text(text_.state(), *file_text_)) {
        text_.set_modified(false);
    }
}

void DocumentFile::format_changed() {
    file_text_.reset(); // the text may be the file's, but the next save has something to write
    other_format_ = true;
    format_during_save_ = true;
    text_.set_modified(true);
}

void DocumentFile::restored() {
    file_text_.reset();
    forget_epochs();
    now_of_epoch(text_.epoch());
    text_.set_modified(true);
}

void DocumentFile::note_mode(unsigned mode) {
    if (mode != 0) {
        place_.mode = static_cast<mode_t>(mode);
    }
}

void DocumentFile::expect_version(const std::string& path, const FileVersion& version) {
    FileStamp stamp;
    stamp.mtime_us = version.mtime_us;
    stamp.changed_us = version.size ? version.changed_us : 0;
    stamp.size = version.size.value_or(0);
    stamp.time_only = true;
    baseline_ = Baseline{path, stamp};
    set_merge_base(FileText{}); // the text the document was made from is not known
    before_merge_.reset();
}

void DocumentFile::set_baseline_stamp(const FileStamp& stamp) {
    if (baseline_) {
        if (stamp.hash != baseline_->stamp.hash) {
            read_back_ = ReadBack::None; // it was about other bytes
            file_text_.reset();          // and so was the text
            merge_base_ = FileText{};
        }
        baseline_->stamp = stamp;
    }
}

// A text too large for the diff window is not kept: it is not merged either.
void DocumentFile::set_merge_base(FileText file) {
    if (file.text != nullptr && file.text->size() > kDiffMaxBytes) {
        file.text.reset();
    }
    merge_base_ = std::move(file);
}

void DocumentFile::merged(const FileStamp& stamp, FileText theirs) {
    if (!before_merge_) {
        before_merge_ = Known{*baseline_, std::move(merge_base_)};
    }
    baseline_->stamp = stamp;
    merge_base_ = std::move(theirs);
    file_text_.reset(); // the text may be as it was after an Undo, but the file is not
}

// What the Undo took back is not asked: GTK joins steps, and the same text can come from other
// ones, so that the changes of another program went from the text without a word. The earliest of
// several merges counts, because the Undos may have gone behind them all. While a save's file is
// read back nothing is known yet: this comes again when the answer is there.
void DocumentFile::look_behind_merge() {
    if (!before_merge_ || saving() || merge_base_.text == before_merge_->base.text) {
        return; // the last: an Undo before this one did it
    }
    baseline_ = before_merge_->baseline;
    merge_base_ = in_no_file_ ? FileText{} : before_merge_->base;
    if (callbacks_.undone_after_merge) {
        callbacks_.undone_after_merge();
    }
}

} // namespace vermilion
