// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What loads, edits, Undos and merges mean for what is known of the file.

#include "flow/document_file.h"

#include <algorithm>
#include <utility>

#include "core/diff_source.h"
#include "core/external_change.h"
#include "core/file_hash.h"
#include "core/file_stamp.h"

namespace vermilion {

DocumentFile::DocumentFile(DocumentText& text, Callbacks callbacks)
    : text_(text), callbacks_(std::move(callbacks)), epoch_(text_.epoch()), newest_(epoch_),
      file_text_(text_.state()) {}

void DocumentFile::begin_load(const std::string& path, const ScanResult& scan,
                              TextEncoding encoding, bool again) {
    if (!again) {
        forget_epochs();
    } else if (!text_.joins_reading()) { // or else no Undo comes back to it: a log grows all day
        keep_epoch();
    }
    leaving_format_.reset();
    location_ = gtkx::ObjectPtr<GFile>::adopt(g_file_new_for_path(path.c_str()));
    made_from(std::nullopt);
    refused_unseen_ = refused_unseen_ || refused_.has_value();
    refused_.reset();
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
        made_from(std::move(loading_baseline_));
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

void DocumentFile::keep_format() {
    if (callbacks_.format) {
        leaving_format_ = callbacks_.format();
    }
}

void DocumentFile::keep_epoch() {
    if (!leaving_format_) {
        keep_format();
    }
    epochs_[epoch_] = Epoch{baseline_, merge_base_, before_merge_, place_, leaving_format_};
    leaving_format_.reset();
}

void DocumentFile::made_from(std::optional<Baseline> baseline) {
    baseline_ = std::move(baseline);
    accepted_.reset();
}

std::optional<Baseline> DocumentFile::baseline() const {
    std::optional<Baseline> known = baseline_;
    if (known && accepted_) {
        known->stamp = accepted_->stamp;
        known->made_from = false;
    }
    return known;
}

std::optional<Baseline> DocumentFile::baseline_for_copy(bool undecided) const {
    if (undecided && before_merge_) {
        return before_merge_->baseline;
    }
    return accepted_ && !accepted_->by_person ? baseline_ : baseline();
}

void DocumentFile::forget_epochs() {
    epochs_.clear();
    saved_.reset();
}

// A save that wrote the file, and knows it. What it wrote holds all that the readings up to its own
// brought, and a text of a later one holds that too. A text from before its reading does not: that
// one keeps what it knew, so that the bar and the question come. Under a new name there was no
// reading before, and the file is this program's alone.
void DocumentFile::saved_for_epochs(std::optional<Baseline> baseline, FileText base) {
    epochs_.erase(saving_own_ ? epochs_.lower_bound(epoch_) : epochs_.begin(), epochs_.end());
    saved_ = Epoch{std::move(baseline), std::move(base), std::nullopt, std::nullopt, std::nullopt};
    saved_oldest_ = saving_own_ ? epoch_ : 0;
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
    } else if (saved_ && now >= saved_oldest_ && now <= saved_newest_) {
        then = *saved_;
    }
    if (!then.baseline && baseline_) { // nobody knows: no file is as it was, and a save asks
        then.baseline = Baseline{baseline_->path, FileStamp{}, false};
        then.baseline->stamp.mtime_us = 1; // long ago
    }
    bar_ends(); // it was about the other text
    made_from(std::move(then.baseline));
    merge_base_ = in_no_file_ ? FileText{} : std::move(then.base);
    before_merge_ = std::move(then.before_merge);
    if (then.place) { // where the name led then: a save refuses to follow it elsewhere
        place_.target = then.place->target;
    }
    if (then.format && callbacks_.format_back) {
        callbacks_.format_back(*then.format);
    }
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

void DocumentFile::expect_version(const std::string& path, const CopyVersion& version) {
    FileStamp stamp;
    stamp.mtime_us = version.mtime_us;
    stamp.changed_us = version.size ? version.changed_us : 0;
    stamp.size = version.size.value_or(0);
    stamp.time_only = true;
    made_from(Baseline{path, stamp, version.made_from});
    set_merge_base(FileText{}); // the text the document was made from is not known
    before_merge_.reset();
}

void DocumentFile::set_baseline_stamp(const FileStamp& stamp) {
    if (!baseline_) {
        return;
    }
    FileStamp& known = accepted_ ? accepted_->stamp : baseline_->stamp;
    const bool first_hash =
        known.time_only && match(version_of(known), version_of(stamp)) == FileMatch::Same;
    if (stamp.hash == known.hash || first_hash) {
        known = stamp;
        return;
    }
    bar_ends();         // it was about other bytes
    file_text_.reset(); // and so was the text
    merge_base_ = FileText{};
    accepted_ = Accepted{stamp, true};
}

void DocumentFile::know_base(const FileStamp& stamp, FileText file, bool same) {
    if (!baseline_ || accepted_ || saving() || merge_base_.text != nullptr ||
        (!same && match(version_of(baseline_->stamp), version_of(stamp)) != FileMatch::Same)) {
        return;
    }
    baseline_->stamp = stamp;
    if (baseline_->made_from) {
        set_merge_base(std::move(file));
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
    made_from(Baseline{baseline_->path, stamp});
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
    made_from(before_merge_->baseline);
    merge_base_ = in_no_file_ ? FileText{} : before_merge_->base;
    if (callbacks_.undone_after_merge) {
        callbacks_.undone_after_merge();
    }
}

} // namespace vermilion
