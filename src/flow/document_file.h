// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// What an open text knows of its file: where it is, what it held last, the saves, and whether the
// text is in it.

#pragma once

#include <gio/gio.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "core/baseline.h"
#include "core/file_place.h"
#include "core/save_watch.h"
#include "core/saved_check.h"
#include "core/text_codec.h"
#include "core/text_format.h"
#include "core/text_merge.h"
#include "core/text_scan.h"
#include "flow/background_task.h"
#include "flow/document_saver.h"
#include "flow/glib_timer.h"
#include "flow/save_host.h"
#include "gtkx/async_guard.h"
#include "gtkx/object_ptr.h"
#include "text/text_state.h"

namespace vermilion {

// How long a save waits for its file to be read back: after that it ends as one that does not
// count, and a look at the file after a save that failed takes no longer either.
inline constexpr unsigned kReadBackLimitMs = 5000;

// The text of an open document, wherever it is kept.
class DocumentText {
public:
    virtual ~DocumentText() = default;
    // As it is now: UTF-8, every line ending an LF. Costs nothing, however long it is.
    virtual TextState state() const = 0;
    // Another number once the text comes from another reading of its file, and the old one again
    // when an Undo goes back behind that (text/text_history.h). Later ones are higher.
    virtual std::uint64_t epoch() const = 0;
    // The flag that says "edited". Setting it may tell DocumentFile::typed_while_saving().
    virtual bool modified() const = 0;
    virtual void set_modified(bool modified) = 0;
};

// Main loop only. The page tells it of every change, Undo, load and merge; it tells the page what
// became of a save. What a save promises stands at EditorPage::save().
class DocumentFile {
public:
    using ReadBack = vermilion::ReadBack;

    struct Callbacks {
        std::function<void()> save_begun; // the writing begins
        // The save ended; runs last and may destroy this object. The error text when Failed.
        std::function<void(DocumentSaver::Outcome, const std::string&)> saved;
        // The flag is another one than before the save, which held it back.
        std::function<void(bool)> modified;
        std::function<void()> edited; // the text is in no file: it needs a recovery copy
        std::function<void()> read_back_late;
        std::function<void()> undone_after_merge; // the file is to be looked at
        // DocumentSaver::Callbacks::before_in_place.
        std::function<void(std::function<void()> go_on)> at_risk;
    };

    // text is borrowed and must outlive this object. What it holds now is in no need of a save: a
    // new document's.
    DocumentFile(DocumentText& text, Callbacks callbacks);

    DocumentFile(const DocumentFile&) = delete;
    DocumentFile& operator=(const DocumentFile&) = delete;

    void save(const std::string& path, const TextFormat& format, bool overwrite_changes,
              bool anywhere);

    // Until the save has written the file; and until that is read back.
    bool writing() const { return saver_ != nullptr || checking_; }
    bool saving() const { return writing() || reading_back_; }
    ReadBack read_back() const { return read_back_; }

    // How a saved file is read back, on a worker thread.
    using SavedChecker =
        std::function<SavedCheck(const std::string&, const std::string&, const TextFormat&)>;
    void set_saved_checker(SavedChecker checker, unsigned limit_ms) {
        saved_checker_ = std::move(checker);
        read_back_limit_ms_ = limit_ms;
    }

    // A load of checked bytes begins; the format that they turned out to have; and its end, `whole`
    // when every byte could be shown. The baseline waits for the end: a load that fails leaves the
    // document without one.
    // `again` when it is the document's own file, whose old text stays in the history: what is
    // known of the file with that text is kept, for moved_in_history().
    void begin_load(const std::string& path, const ScanResult& scan, TextEncoding encoding,
                    bool again = false);
    void take_format(const EditorText& read);
    void loaded(bool whole);
    // An Undo or a Redo has run. Before a reload the file is another one than the text was made
    // from: it counts as changed again, so that a save asks; and behind the reload it does not any
    // more. Once a save has written the file, it is the document's whatever text of before comes
    // back. Where it is not known what a text was made from, a save asks.
    void moved_in_history() { look_behind_reload(); }
    const TextFormat& loaded_format() const { return loading_format_; }
    bool loaded_mixed() const { return loaded_mixed_; }

    // The text changed.
    void text_changed() { edited_while_writing_ = edited_while_writing_ || writing(); }
    // The flag changed. True when it was typed while a save is under way, which is told at once;
    // any other change of the flag during a save is told at its end.
    bool typed_while_saving(bool modified);
    // An Undo has run.
    void undone();
    // The end of an Undo or a Redo: the text decides what the flag is, which is set and returned.
    bool settle_after_history();
    // Another format was chosen, so the next save has something to write.
    void format_changed();
    // The text came from a recovery copy.
    void restored();

    const FilePlace& place() const { return place_; }
    void note_mode(unsigned mode);
    void expect_place(FilePlace place) { place_ = std::move(place); }

    const std::optional<Baseline>& baseline() const { return baseline_; }
    void set_baseline_stamp(const FileStamp& stamp);
    void expect_version(const std::string& path, const FileVersion& version);

    // The text that the baseline is about, for a merge; null when there is none.
    const FileText& merge_base() const { return merge_base_; }
    // The text took the changes of the file, which is `theirs` with this stamp. Needs a baseline.
    void merged(const FileStamp& stamp, FileText theirs);

private:
    // What is known of the file.
    struct Known {
        Baseline baseline;
        FileText base;
    };

    void on_saved(DocumentSaver::Outcome outcome, const std::string& error);
    void check_file(const std::string& path, const std::string& written, const TextFormat& format,
                    bool overwrite_changes);
    void look_at_file(const std::string& path, const std::string& written, const TextFormat& format,
                      bool with_hash);
    void begin_save(const std::string& path, const std::string& written, const TextFormat& format,
                    std::optional<Baseline> known);
    void read_file_back(const FileStamp& wrote);
    void on_read_back(const std::string& path, const SavedCheck& check);
    void on_late_read_back(const std::string& path, const SavedCheck& check);
    void take_read_back(const std::string& path, const SavedCheck& check);
    void end_read_back();
    void look_after_failure(DocumentSaver::Outcome outcome, const std::string& error);
    void end_failed(bool as_it_was, DocumentSaver::Outcome outcome, const std::string& error);
    void forget_read_back();
    void end_save(DocumentSaver::Outcome outcome, const std::string& error);
    void set_merge_base(FileText file);
    void look_behind_merge();
    bool look_behind_reload(); // whether the text is of another reading now
    void keep_epoch();
    void forget_epochs();
    void saved_for_all_epochs(std::optional<Baseline> baseline, FileText base);
    void now_of_epoch(std::uint64_t epoch);
    void settle_modified();

    DocumentText& text_;
    Callbacks callbacks_;
    gtkx::ObjectPtr<GFile> location_;      // of its file; null for a document without one
    std::unique_ptr<DocumentSaver> saver_; // set while the text is saved
    // The file's path and stamp as they were when the text and the file were last equal; set by
    // a load of checked bytes once it ends well, by a save once its file is read back and by
    // expect_version(); dropped by begin_load() and when a save has written the file. After a save
    // that went wrong: the stamp of what the file holds instead.
    std::optional<Baseline> baseline_;
    // The text that `baseline_` is about, for a merge; null when there is none.
    FileText merge_base_;
    // What was known before the first merge since the last load or good save; and whether an
    // Undo has come since the last save wrote the file.
    std::optional<Known> before_merge_;
    // What is known with the text of another epoch than epoch_, which baseline_ is of. The text's
    // own is another one still while an Undo waits for the end of a save.
    struct Epoch {
        std::optional<Baseline> baseline; // none: nobody knows
        FileText base;
        std::optional<Known> before_merge;
    };
    std::map<std::uint64_t, Epoch> epochs_; // since the last good save
    // What that save wrote, for all epochs up to the newest one then.
    std::optional<Epoch> saved_;
    std::uint64_t saved_newest_ = 0;
    std::uint64_t epoch_;
    std::uint64_t newest_;
    bool undone_since_written_ = false;
    bool undone_while_saving_ = false; // an Undo since the save under way took the text
    // While checked bytes load: the baseline they bring, set as baseline_ when the load ends well.
    std::optional<Baseline> loading_baseline_;
    TextFormat loading_format_; // and the format of the file then
    bool loaded_mixed_ = false;
    FilePlace place_; // place()
    // The save under way: the mark that keeps the recovery copies until it has ended well, the file
    // that it writes, and whether that is the document's own.
    std::shared_ptr<SaveUnderWay> under_way_;
    std::string written_;
    bool saving_own_ = false;
    // save() is reading the file's time, before it starts the saver or after a save that failed.
    bool checking_ = false;
    // The read back of a save: under way, its number (an answer with an older one is dropped), what
    // it found and its time limit.
    bool reading_back_ = false;
    unsigned read_number_ = 0;
    ReadBack read_back_ = ReadBack::None;
    SavedChecker saved_checker_ = check_saved_file;
    unsigned read_back_limit_ms_ = kReadBackLimitMs;
    GlibTimer read_back_timer_;
    // The text is in no file, as far as is known: a save went wrong and none has gone well since.
    bool in_no_file_ = false;
    // The text's modified flag at the start of the save, whose changes end_save() passes on; and
    // whether the text changed while the file was written.
    bool modified_before_save_ = false;
    bool edited_while_writing_ = false;
    // Another format was chosen since the save that wrote the file last (format_changed()).
    bool other_format_ = false;
    bool format_during_save_ = false; // chosen since the save under way took its text
    // The format of the latest save, which the file is compared in.
    TextFormat saved_format_;
    // The text of the save that is under way; and written out, which a worker thread does.
    TextState saving_state_;
    std::shared_ptr<const std::string> saving_text_;
    // The text that the file holds, or that a new document starts with: an Undo or a Redo
    // that comes to it makes the document unmodified. None while the file holds something else: a
    // recovered text, a save that went wrong, Keep mine, a merge, another format to save in.
    std::optional<TextState> file_text_;
    // The looks at a link and the reads of the file back; their answers never outlive this object.
    BackgroundScope checks_;
    gtkx::AsyncGuard<DocumentFile> guard_{this}; // last member: it goes first
};

} // namespace vermilion
